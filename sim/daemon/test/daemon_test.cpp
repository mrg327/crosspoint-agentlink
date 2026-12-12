// Link mode B end to end: an isolated real agentlinkd on a pty, an agentlink::Link as the device,
// fake Copilot sessions through the real hook binary. Env: SIM_CORE_BIN (else core_build.py runs).
#include <AgentLink/Link.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include "../RealDaemon.h"
#include "SimHost.h"

using namespace agentlink;

namespace {

int failures = 0;

#define CHECK(cond)                                         \
  do {                                                      \
    if (!(cond)) {                                          \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                           \
    }                                                       \
  } while (0)

std::string dirOf(const std::string& p) { return p.substr(0, p.rfind('/')); }

std::string readFile(const std::string& path) {
  std::ifstream f(path);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::string fixture(const char* name) { return readFile(dirOf(__FILE__) + "/../fixtures/" + name + ".json"); }

std::string coreBin() {
  if (const char* e = std::getenv("SIM_CORE_BIN")) return e;
  const std::string cmd = "python3 '" + dirOf(__FILE__) + "/../core_build.py' '" + dirOf(__FILE__) + "/../../..'";
  FILE* p = popen(cmd.c_str(), "r");
  char line[1024] = {};
  if (p && fgets(line, sizeof line, p)) {
    std::string s = line;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    pclose(p);
    return s;
  }
  if (p) pclose(p);
  return {};
}

// Ticks the link (and the daemon's hooks) until `cond` holds or `ms` of real time pass.
template <class F>
bool waitFor(Link& link, uint32_t ms, F cond) {
  const uint32_t start = sim::nowMs();
  while (sim::nowMs() - start < ms) {
    link.tick(sim::nowMs());
    if (cond()) return true;
    usleep(5000);
  }
  link.tick(sim::nowMs());
  return cond();
}

}  // namespace

int main() {
  sim::setWallClock(true);
  const std::string bin = coreBin();
  if (bin.empty()) {
    std::printf("FAIL no core binaries (SIM_CORE_BIN or core_build.py)\n");
    return 1;
  }

  char tmpl[] = "/tmp/alsim-XXXXXX";
  if (!mkdtemp(tmpl)) return 1;
  const std::string home = tmpl;

  sim::PtyPort port;
  CHECK(port.open());
  std::printf("pty %s home %s\n", port.slavePath().c_str(), home.c_str());

  // The device's LinkConfig, as AgentLinkService::makeConfig builds it for the X4 Pro.
  LinkConfig cfg;
  cfg.board = "x4pro";
  cfg.fw = "2.1.0-agentlink";
  cfg.uid[0] = 0x02;
  cfg.uid[5] = static_cast<uint8_t>(getpid());
  cfg.dispW = 480;
  cfg.dispH = 800;
  cfg.nbtn = 7;
  cfg.touch = true;
  cfg.keys = true;
  cfg.graph = true;
  cfg.usage = true;
  Link link(port, cfg);

  sim::RealDaemon daemon;
  sim::DaemonOptions opts;
  opts.binDir = bin;
  opts.homeDir = home;
  opts.usbPort = port.slavePath();
  opts.logPath = home + "/daemon.log";
  opts.answerWindowS = 20;
  const uint32_t t0 = sim::nowMs();
  if (!daemon.start(opts)) {
    std::printf("FAIL daemon start; log:\n%s\n", readFile(opts.logPath).c_str());
    return 1;
  }
  CHECK(waitFor(link, 15000, [&] { return link.state() == LinkState::Linked; }));
  std::printf("linked %u ms after spawn (minor %u, host %s)\n", sim::nowMs() - t0, link.peerMinor(), link.hostName());
  if (link.state() != LinkState::Linked) std::printf("daemon log:\n%s\n", readFile(opts.logPath).c_str());

  int code = -1;
  const std::string status = daemon.cli({"status"}, &code);
  if (code != 0) std::printf("status rc %d err: %s\n", code, readFile(home + "/cli.err").c_str());
  CHECK(code == 0);
  CHECK(!status.empty());

  // A session appears from hooks.
  const int start = daemon.hook("sessionStart", fixture("sessionStart"));
  CHECK(waitFor(link, 5000, [&] { return daemon.hookDone(start); }));
  CHECK(daemon.hookExit(start) == 0);
  daemon.hook("userPromptSubmitted", fixture("userPromptSubmitted"));
  CHECK(waitFor(link, 5000, [&] { return link.model().sessionCount() == 1; }));
  const uint32_t sid = link.model().sessionCount() ? link.model().session(0).sid : 0;
  CHECK(sid != 0);

  // ask_user blocks its hook until the device answers.
  const int ask = daemon.hook("preToolUse", fixture("preToolUse_ask_user"));
  CHECK(waitFor(link, 8000, [&] { return link.model().attentionCount() == 1; }));
  uint32_t rid = 0;
  if (link.model().attentionCount() == 1) {
    const Attention& a = link.model().attention(0);
    rid = a.rid;
    CHECK(a.kind == AL_ATT_KIND_QUESTION);
    CHECK(a.questionCount == 2);
    CHECK(std::string(a.questions[0].header) == "Language");
    CHECK(a.questions[0].optCount == 2);
    CHECK(std::string(a.questions[0].opts[1]) == "Go");
  }
  CHECK(!daemon.hookDone(ask));

  const uint8_t picks[2] = {0b10, 0b01};  // Go; the boolean's first option (yes)
  CHECK(link.answer(rid, picks, 2, GRANT_HOLD_MS + 100) != 0);
  CHECK(waitFor(link, 8000, [&] { return daemon.hookDone(ask); }));
  const std::string out = daemon.hookStdout(ask);
  std::printf("ask_user hook: exit %d stdout %s", daemon.hookExit(ask), out.c_str());
  CHECK(daemon.hookExit(ask) == 0);
  CHECK(out.find("{\\\"Language\\\":\\\"Go\\\",\\\"Proceed\\\":true}") != std::string::npos);
  CHECK(waitFor(link, 3000, [&] { return link.model().attentionCount() == 0; }));

  daemon.stop();
  // stop() removes the scratch home.
  CHECK(access(home.c_str(), F_OK) != 0);
  std::printf(failures ? "daemon_test FAILED (%d)\n" : "daemon_test OK\n", failures);
  return failures ? 1 : 0;
}
