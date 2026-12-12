// Runner tests: parser, CBOR diagnostic notation, ScriptPort, PNG goldens and the interpreter over
// a fake target. Plain main; nonzero exit on failure.

#include <AgentLink/Frame.h>
#include <SimHost.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "../CborDiag.h"
#include "../Interpreter.h"
#include "../Png.h"
#include "../Scenario.h"
#include "../ScriptPort.h"
#include "../Vectors.h"

namespace fs = std::filesystem;
static int failures = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    if (!(cond)) {                                           \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                            \
    }                                                        \
  } while (0)

static void testCbor() {
  sim::CValue v;
  std::string err;
  CHECK(sim::parseDiag("{0: 6, 1: 42, 3: {0: 1, 2: \"Fix tests\"}}", v, err));
  const auto bytes = sim::encodeCbor(v);
  CHECK(bytes.size() > 10 && bytes[0] == 0xA3 && bytes[1] == 0x00 && bytes[2] == 0x06 && bytes[4] == 0x18);
  sim::CValue back;
  CHECK(sim::decodeCbor(bytes.data(), bytes.size(), back, err));
  CHECK(back.equals(v));
  CHECK(sim::toDiag(back) == "{0: 6, 1: 42, 3: {0: 1, 2: \"Fix tests\"}}");

  CHECK(sim::parseDiag("[-1, -25, true, null, 1.5, h'0aff', {key: [1, 2]}]", v, err));
  CHECK(sim::toDiag(v) == "[-1, -25, true, null, 1.5, h'0aff', {\"key\": [1, 2]}]");
  const auto b2 = sim::encodeCbor(v);
  CHECK(sim::decodeCbor(b2.data(), b2.size(), back, err) && back.equals(v));
  CHECK(!sim::parseDiag("{1: }", v, err));
  CHECK(!sim::parseDiag("[1, 2", v, err));

  sim::CValue pat, act;
  sim::parseDiag("{2: [1, 2]}", pat, err);
  sim::parseDiag("{1: 7, 2: [1, 2, 3]}", act, err);
  CHECK(sim::matchSubset(pat, act));
  sim::parseDiag("{2: [2]}", pat, err);
  CHECK(!sim::matchSubset(pat, act));
  CHECK(sim::typeId("attention") == 6 && sim::typeId("12") == 12 && sim::typeId("nope") < 0);
}

static void testVectors() {
  std::vector<uint8_t> b;
  CHECK(sim::vectorBytes("base/attention_ask_questions", b));
  sim::CValue v;
  std::string err;
  CHECK(sim::decodeCbor(b.data(), b.size(), v, err));
  const sim::CValue* t = sim::mapGet(v, 0);
  CHECK(t && t->i == 6);
  CHECK(!sim::vectorBytes("base/none", b));
}

static void testPort() {
  sim::ScriptPort p;
  CHECK(p.inject({0xA1, 0x00, 0x01}));
  uint8_t buf[64];
  const size_t n = p.read(buf, sizeof(buf));
  CHECK(n > 3 && buf[0] == 0 && buf[n - 1] == 0);
  CHECK(p.read(buf, sizeof(buf)) == 0);

  uint8_t frame[64];
  const uint8_t payload[] = {0xA1, 0x00, 0x08};
  const size_t fn = agentlink::encodeFrame(payload, sizeof(payload), frame, sizeof(frame));
  p.write(frame, fn / 2);
  p.write(frame + fn / 2, fn - fn / 2);
  const auto sent = p.takeSent();
  CHECK(sent.size() == 1 && sent[0] == std::vector<uint8_t>(payload, payload + 3));
  CHECK(p.takeSent().empty());
}

static void testPng(const std::string& dir) {
  std::string gray(40 * 30, '\xFF');
  for (int i = 0; i < 40; ++i) gray[5 * 40 + i] = 0;
  const sim::BitImage img = sim::toBitImage(gray, 40, 30);
  std::string err;
  CHECK(sim::writeBitPng(dir + "/a.png", img, err));
  sim::BitImage back;
  CHECK(sim::readBitPng(dir + "/a.png", back, err));
  CHECK(sim::diffImages(img, back).changed == 0);
  back.white[3] ^= 1;
  CHECK(sim::diffImages(img, back).changed == 1);
  CHECK(sim::writeDiffPng(dir + "/d.png", img, back, err));
  std::ifstream f(dir + "/a.png", std::ios::binary);
  char sig[4];
  f.read(sig, 4);
  CHECK(sig[1] == 'P' && sig[2] == 'N' && sig[3] == 'G');
}

static void testParser() {
  sim::Scenario sc;
  std::vector<std::string> errs;
  CHECK(sim::parseScenarioText("# c\nlink daemon\nboot  # go\nexpect log \"a # b\"\n", "x.scn", sc, errs));
  CHECK(sc.linkMode == "daemon" && sc.commands.size() == 3);
  CHECK(sc.commands[2].args[1] == "a # b" && sc.commands[2].line == 4);
  errs.clear();
  CHECK(!sim::parseScenarioText("boot\nfly 3\ntap 1\n", "x.scn", sc, errs));
  CHECK(errs.size() == 2 && errs[0] == "x.scn:2: unknown command 'fly'");
}

// A device that answers any received byte with a `cmd` envelope and shows a tiny screen.
class FakeTarget : public sim::Target {
 public:
  explicit FakeTarget(sim::ScriptPort& p) : port_(p) {}
  void boot() override {
    booted = true;
    model_.sessionFor(7, true, 0);
  }
  void run(uint32_t ms) override {
    sim::advanceMs(ms);
    uint8_t b[256];
    if (port_.read(b, sizeof(b)) > 0) {
      const uint8_t env[] = {0xA3, 0x00, 0x08, 0x01, 0x05, 0x03, 0xA2, 0x00, 0x01, 0x01, 0x63, 'a', 'b', 'c'};
      uint8_t frame[64];
      port_.write(frame, agentlink::encodeFrame(env, sizeof(env), frame, sizeof(frame)));
    }
  }
  std::string topActivity() override { return "AgentHome"; }
  const agentlink::Model* model() override { return booted ? &model_ : nullptr; }
  int linkState() override { return 1; }
  bool screen(std::string& gray, int& w, int& h) override {
    w = 16, h = 8;
    gray.assign(w * h, '\xFF');
    gray[3] = shade;
    return true;
  }
  bool booted = false;
  char shade = 0;

 private:
  sim::ScriptPort& port_;
  agentlink::Model model_;
};

static std::string runText(const std::string& text, const std::string& out, bool update, char shade,
                           sim::RunResult& res) {
  sim::Scenario sc;
  std::vector<std::string> errs;
  if (!sim::parseScenarioText(text, "t.scn", sc, errs)) return errs[0];
  sim::ScriptPort port;
  FakeTarget t(port);
  t.shade = shade;
  sim::RunOptions o;
  o.name = "t";
  o.outDir = out;
  o.goldenRoot = out + "/golden";
  o.logPath = out + "/device.log";
  o.update = update;
  fs::create_directories(out);
  std::ofstream(o.logPath) << "boot ok\nhello world\n";
  res = sim::runScenario(sc, t, &port, nullptr, o);
  return "";
}

static void testInterpreter(const std::string& dir) {
  sim::RunResult r;
  const std::string good =
      "boot\nrun 100\ntap 10 20\nswipe 1 1 9 9\nrecv cbor {0: 6, 1: 1}\nrun 10\n"
      "expect screen AgentHome\nexpect tx cmd {0: 1}\nexpect no-tx cmd\n"
      "expect model sessions.count == 1\nexpect model sessions.0.sid == 7\nexpect link up\n"
      "expect log \"hello world\"\nwait-until screen AgentHome timeout 200\n";
  CHECK(runText(good, dir + "/i1", false, 0, r).empty());
  for (const auto& f : r.failures) printf("  unexpected: %s\n", f.c_str());
  CHECK(r.ok);

  CHECK(runText("boot\nrecv cbor {0: 6}\nrun 10\nexpect tx cmd {0: 2}\n"
                "expect screen Nope\nexpect model sessions.count == 3\nexpect log \"zzz\"\nexpect tx kb_text\n",
                dir + "/i2", false, 0, r)
            .empty());
  CHECK(!r.ok && r.failures.size() == 5);
  CHECK(!r.failures.empty() && r.failures[0].rfind("t.scn:4:", 0) == 0);

  // Goldens: missing fails, --update writes, match passes, a changed pixel fails with a diff.
  const std::string shotScn = "boot\nshot home\n";
  CHECK(runText(shotScn, dir + "/g", false, 0, r).empty() && !r.ok && r.shots[0].status == "missing");
  CHECK(runText(shotScn, dir + "/g", true, 0, r).empty() && r.ok && r.shots[0].status == "new");
  CHECK(runText(shotScn, dir + "/g", false, 0, r).empty() && r.ok && r.shots[0].status == "match");
  CHECK(runText(shotScn, dir + "/g", false, '\xFF', r).empty() && !r.ok && r.shots[0].diffPixels == 1);
  CHECK(fs::exists(dir + "/g/home.diff.png"));
  CHECK(sim::resultJson(r).find("\"ok\": false") != std::string::npos);

  // Captures: `$s` binds body key 1, `id $c` the envelope id; later lines use them.
  CHECK(runText("boot\nrecv cbor {0: 6}\nrun 10\nexpect tx cmd {0: 1, 1: $s} id $c\n"
                "recv cbor {0: 9, 2: $c, 3: $s}\nrun 10\nexpect tx cmd {1: $s, 0: 1} id $c\n",
                dir + "/c1", false, 0, r)
            .empty());
  for (const auto& f : r.failures) printf("  unexpected: %s\n", f.c_str());
  CHECK(r.ok);
  CHECK(runText("boot\nrecv cbor {0: 6}\nrun 10\nexpect tx cmd {0: $a, 1: $a}\n", dir + "/c2", false, 0, r).empty() &&
        !r.ok);
  CHECK(runText("boot\nrecv cbor {2: $nope}\n", dir + "/c3", false, 0, r).empty() && !r.ok);

  CHECK(runText("tap 1 x\n", dir + "/e", false, 0, r).empty() && !r.ok && r.failures.size() == 1);
  CHECK(runText("expect hook a exit 0\n", dir + "/e", false, 0, r).empty() && !r.ok);
}

int main() {
  const std::string dir = (fs::current_path() / "runner_test_out").string();
  fs::remove_all(dir);
  fs::create_directories(dir);
  sim::setInstanceDir(dir + "/inst");
  testCbor();
  testVectors();
  testPort();
  testPng(dir);
  testParser();
  testInterpreter(dir);
  fs::remove_all(dir);
  if (failures) return printf("%d failure(s)\n", failures), 1;
  printf("runner_test: all passed\n");
  return 0;
}
