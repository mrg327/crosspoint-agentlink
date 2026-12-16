// crosspoint-sim: runs one scenario against the real firmware. Thin on purpose: the logic is in
// Interpreter.cpp, which tests cover without the firmware.

#include <AgentLink/Link.h>
#include <SimHost.h>
#include <app/SimApp.h>
#include <daemon/RealDaemon.h>
#include <link/WsPort.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>

#include "Interpreter.h"
#include "Scenario.h"
#include "ScriptPort.h"

#ifdef SIM_SDL
#include <window/SdlView.h>
#endif

namespace {

namespace fs = std::filesystem;

class AppTarget : public sim::Target {
 public:
  void boot() override { sim::app::boot(sim::app::BootOptions{}); }
  void run(uint32_t ms) override { sim::app::run(ms); }
  std::string topActivity() override { return sim::app::topActivity(); }
  const agentlink::Model* model() override {
    auto* l = sim::app::link();
    return l ? &l->model() : nullptr;
  }
  int linkState() override {
    auto* l = sim::app::link();
    return !l ? -1 : l->state() == agentlink::LinkState::Linked ? 1 : 0;
  }
  bool screen(std::string& gray, int& w, int& h) override { return sim::logicalGray(gray, w, h); }
};

class AppDaemon : public sim::DaemonControl {
 public:
  AppDaemon(sim::PtyPort& pty, const std::string& binDir, const fs::path& out) : pty_(pty) {
    // A unix socket path must stay short, so the daemon's home is not under the output dir.
    opts_.binDir = binDir;
    // Unique per run, and the "alsim-" prefix lets RealDaemon::stop() remove it.
    // SIM_TMP: a parent dir scripts/sim removes even when it kills this process.
    const char* parent = getenv("SIM_TMP");
    std::string tmpl = std::string(parent && *parent ? parent : "/tmp") + "/alsim-XXXXXX";
    if (mkdtemp(tmpl.data())) opts_.homeDir = tmpl;
    opts_.logPath = (out / "daemon.log").string();
  }
  ~AppDaemon() override {
    daemon_.stop();
    std::error_code ec;
    if (!opts_.homeDir.empty()) fs::remove_all(opts_.homeDir, ec);
  }
  bool start(std::string& err) override {
    if (opts_.binDir.empty()) return err = "no --core-bin given", false;
    if (opts_.homeDir.empty()) return err = "mkdtemp failed", false;
    opts_.usbPort = pty_.slavePath();
    if (!daemon_.start(opts_)) return err = "see daemon.log", false;
    return true;
  }
  int hook(const std::string& event, const std::string& json, bool tty) override {
    return daemon_.hook(event, json, tty);
  }
  bool hookDone(int h) override { return daemon_.hookDone(h); }
  int hookExit(int h) override { return daemon_.hookExit(h); }
  std::string hookStdout(int h) override { return daemon_.hookStdout(h); }

 private:
  sim::PtyPort& pty_;
  sim::DaemonOptions opts_;
  sim::RealDaemon daemon_;
};

struct Args {
  std::string scenario, out, name, goldenRoot = "sim/golden", coreBin;
  bool update = false, echo = false;
  // Interactive window (--window) and the ws link smoke test (--ws-smoke).
  bool window = false, headless = false, linkNone = false;
  int scale = 1;
  double speed = 1.0;
  double smokeS = 0;
  std::string ws = "127.0.0.1:7878";
};

bool parseArgs(int argc, char** argv, Args& a) {
  for (int i = 1; i < argc; ++i) {
    const std::string k = argv[i];
    auto next = [&](std::string& dst) { return i + 1 < argc ? (dst = argv[++i], true) : false; };
    if (k == "--scenario" && next(a.scenario)) continue;
    if (k == "--out" && next(a.out)) continue;
    if (k == "--name" && next(a.name)) continue;
    if (k == "--golden-root" && next(a.goldenRoot)) continue;
    if (k == "--core-bin" && next(a.coreBin)) continue;
    std::string v;
    if (k == "--scale" && next(v)) {
      a.scale = atoi(v.c_str());
      if (a.scale < 1 || a.scale > 8) return fprintf(stderr, "--scale takes 1..8\n"), false;
      continue;
    }
    if (k == "--speed" && next(v)) {
      a.speed = atof(v.c_str());
      if (!(a.speed > 0)) return fprintf(stderr, "--speed takes a number above 0\n"), false;
      continue;
    }
    if (k == "--ws" && next(a.ws)) continue;
    if (k == "--ws-smoke" && next(v)) {
      a.smokeS = atof(v.c_str());
      continue;
    }
    if (k == "--link" && next(v)) {
      if (v != "none" && v != "daemon") return fprintf(stderr, "--link takes none or daemon\n"), false;
      a.linkNone = v == "none";
      continue;
    }
    if (k == "--window")
      a.window = true;
    else if (k == "--headless")
      a.headless = true;
    else if (k == "--update")
      a.update = true;
    else if (k == "--echo")
      a.echo = true;
    else
      return fprintf(stderr, "bad argument: %s\n", k.c_str()), false;
  }
  if (a.window && a.headless) return fprintf(stderr, "--window and --headless exclude each other\n"), false;
  if (a.window && !a.scenario.empty())
    return fprintf(stderr, "--window runs the device interactively; it does not take --scenario\n"), false;
  if (a.window || a.smokeS > 0) {
    if (a.out.empty()) a.out = "build/sim-window";
    return true;
  }
  if (a.scenario.empty() || a.out.empty()) {
    fprintf(stderr,
            "usage: crosspoint-sim --scenario <file.scn> --out <dir> [--name <n>] [--golden-root <dir>] "
            "[--update] [--echo] [--core-bin <dir>] [--headless]\n"
            "       crosspoint-sim --window [--scale N] [--speed N] [--ws host:port | --link none] [--out <dir>]\n");
    return false;
  }
  if (a.name.empty()) a.name = fs::path(a.scenario).stem().string();
  return true;
}

}  // namespace

// Interactive modes: the real firmware, linked to a running daemon over ws://.
// `window` shows it; otherwise (--ws-smoke) it runs headless until the link is up.
int runLive(const Args& args) {
#ifndef SIM_SDL
  if (args.window) {
    fprintf(stderr, "built without SDL; reconfigure with -DSIM_SDL=ON\n");
    return 2;
  }
#endif
  const fs::path out = fs::absolute(args.out);
  fs::create_directories(out / "inst");
  sim::setInstanceDir((out / "inst").string());
  sim::setLogFile((out / "device.log").string());
  sim::setEcho(args.echo);

  sim::WsPort ws(args.ws);
  sim::setPort(args.linkNone ? nullptr : &ws);
  sim::app::boot(sim::app::BootOptions{});

  // The virtual clock follows real time times --speed (so firmware delay() scales too); the window
  // can freeze it and step it by 100 ms.
  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  auto last = start;
  auto elapsedS = [&] { return std::chrono::duration<double>(Clock::now() - start).count(); };
  auto advance = [&](bool paused, unsigned steps) {
    const auto now = Clock::now();
    const auto dt = std::chrono::duration_cast<std::chrono::microseconds>(now - last).count();
    last = now;
    if (!paused) sim::advanceUs(static_cast<uint64_t>(double(dt) * args.speed));
    if (steps) sim::advanceMs(100 * steps);
    sim::app::loopOnce();
  };

#ifdef SIM_SDL
  if (args.window) {
    sim::SdlView view;
    if (!view.open(args.scale, "CrossPoint sim")) return 1;
    fprintf(stderr, "crosspoint-sim: window open; link %s\n", args.linkNone ? "off" : args.ws.c_str());
    while (view.poll()) {
      advance(view.paused(), view.takeSteps());
      view.present();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return 0;
  }
#endif
  while (elapsedS() < args.smokeS) {
    advance(false, 0);
    auto* l = sim::app::link();
    if (l && l->state() == agentlink::LinkState::Linked) {
      fprintf(stderr, "ws link up after %.1f s\n", elapsedS());
      return 0;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  fprintf(stderr, "ws link not up after %.1f s\n", args.smokeS);
  return 1;
}

int main(int argc, char** argv) {
  Args args;
  if (!parseArgs(argc, argv, args)) return 2;
  if (args.window || args.smokeS > 0) return runLive(args);

  sim::Scenario scenario;
  std::vector<std::string> errors;
  if (!sim::parseScenario(args.scenario, scenario, errors)) {
    for (const auto& e : errors) fprintf(stderr, "%s\n", e.c_str());
    return 1;
  }

  const fs::path out = fs::absolute(args.out);
  fs::create_directories(out / "inst");
  sim::setInstanceDir((out / "inst").string());
  sim::setLogFile((out / "device.log").string());
  sim::setEcho(args.echo);

  sim::ScriptPort script;
  sim::PtyPort pty;
  std::unique_ptr<sim::TapPort> tap;
  std::unique_ptr<AppDaemon> daemon;
  sim::Wire* wire = nullptr;
  if (scenario.linkMode == "script") {
    sim::setPort(&script);
    wire = &script;
  } else if (scenario.linkMode == "daemon") {
    if (!pty.open()) {
      fprintf(stderr, "cannot open a pseudo-terminal\n");
      return 1;
    }
    tap = std::make_unique<sim::TapPort>(pty);
    daemon = std::make_unique<AppDaemon>(pty, args.coreBin, out);
    sim::setPort(tap.get());
    sim::setWallClock(true);
    wire = tap.get();
  } else {
    sim::setPort(nullptr);
  }

  sim::RunOptions opts;
  opts.name = args.name;
  opts.outDir = out.string();
  opts.goldenRoot = args.goldenRoot;
  opts.logPath = (out / "device.log").string();
  opts.update = args.update;

  AppTarget target;
  const sim::RunResult r = sim::runScenario(scenario, target, wire, daemon.get(), opts);
  std::ofstream(out / "result.json") << sim::resultJson(r);
  for (const auto& f : r.failures) fprintf(stderr, "%s\n", f.c_str());
  return r.ok ? 0 : 1;
}
