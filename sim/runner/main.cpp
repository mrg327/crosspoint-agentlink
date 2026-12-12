// crosspoint-sim: runs one scenario against the real firmware. Thin on purpose: the logic is in
// Interpreter.cpp, which tests cover without the firmware.

#include <AgentLink/Link.h>
#include <SimHost.h>
#include <app/SimApp.h>
#include <daemon/RealDaemon.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>

#include "Interpreter.h"
#include "Scenario.h"
#include "ScriptPort.h"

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
    if (k == "--update")
      a.update = true;
    else if (k == "--echo")
      a.echo = true;
    else
      return fprintf(stderr, "bad argument: %s\n", k.c_str()), false;
  }
  if (a.scenario.empty() || a.out.empty()) {
    fprintf(stderr,
            "usage: crosspoint-sim --scenario <file.scn> --out <dir> [--name <n>] [--golden-root <dir>] "
            "[--update] [--echo] [--core-bin <dir>]\n");
    return false;
  }
  if (a.name.empty()) a.name = fs::path(a.scenario).stem().string();
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  Args args;
  if (!parseArgs(argc, argv, args)) return 2;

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
