#include "Interpreter.h"

#include <SimHost.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "CborDiag.h"
#include "Png.h"
#include "Vectors.h"

namespace sim {

namespace {

namespace fs = std::filesystem;

bool toLong(const std::string& s, long& out) {
  char* end = nullptr;
  out = strtol(s.c_str(), &end, 10);
  return !s.empty() && *end == 0;
}

// One value read from the model: a number or a string.
struct ModelValue {
  bool isText = false;
  long n = 0;
  std::string s;
};

std::string clip(std::string s, size_t n = 160) {
  if (s.size() > n) s = s.substr(0, n) + "...";
  return s;
}

class Interp {
 public:
  Interp(const Scenario& sc, Target& t, Wire* w, DaemonControl* d, const RunOptions& o)
      : sc_(sc), t_(t), wire_(w), daemon_(d), o_(o) {}

  RunResult run() {
    const auto start = std::chrono::steady_clock::now();
    res_.name = o_.name;
    for (const auto& c : sc_.commands) {
      if (!exec(c)) break;
    }
    res_.frames = frameCount();
    res_.durationMs = static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
    res_.ok = res_.failures.empty();
    return res_;
  }

 private:
  // A failed check: recorded, the scenario goes on.
  void fail(const Command& c, const std::string& msg) {
    res_.failures.push_back(sc_.path + ":" + std::to_string(c.line) + ": " + msg);
  }
  // A scenario or setup error: recorded, the scenario stops.
  bool fatal(const Command& c, const std::string& msg) {
    fail(c, msg);
    return false;
  }

  bool exec(const Command& c) {
    const auto& a = c.args;
    const std::string& n = c.name;
    long v[5];
    if (n == "link") return true;
    if (n == "boot") return t_.boot(), true;
    if (n == "run") {
      if (!toLong(a[0], v[0]) || v[0] < 0) return fatal(c, "run needs a number of ms");
      return t_.run(static_cast<uint32_t>(v[0])), true;
    }
    if (n == "tap" || n == "hold") return touchCmd(c);
    if (n == "swipe") return swipe(c);
    if (n == "touch") return touchPrimitive(c);
    if (n == "press") return press(c);
    if (n == "button") {
      Button b;
      if ((a[0] != "down" && a[0] != "up") || !buttonFromName(a[1].c_str(), b)) {
        return fatal(c, "usage: button down|up <back|confirm|left|right|up|down|power|home>");
      }
      warnIfUnwired(c, b);
      return setButton(b, a[0] == "down"), true;
    }
    if (n == "usb") {
      if (a[0] != "on" && a[0] != "off") return fatal(c, "usage: usb on|off");
      return setUsbPower(a[0] == "on"), true;
    }
    if (n == "recv") return recv(c);
    if (n == "expect") return expect(c);
    if (n == "shot") return shot(c);
    if (n == "daemon") return daemonCmd(c);
    if (n == "hook") return hook(c);
    if (n == "wait-hook") return waitHook(c);
    if (n == "wait-until") return waitUntil(c);
    return fatal(c, "unknown command " + n);
  }

  // ---- Input ----------------------------------------------------------------------------------
  bool coords(const Command& c, size_t first, size_t count, long* out) {
    for (size_t i = 0; i < count; ++i) {
      if (!toLong(c.args[first + i], out[i])) return fatal(c, "'" + c.args[first + i] + "' is not a number"), false;
    }
    return true;
  }

  bool touchCmd(const Command& c) {
    long v[3];
    const bool hold = c.name == "hold";
    if (!coords(c, 0, hold ? 3 : 2, v)) return false;
    const int x = static_cast<int>(v[0]), y = static_cast<int>(v[1]);
    setTouchLogical(true, x, y);
    t_.run(hold ? static_cast<uint32_t>(v[2]) : 60);
    setTouchLogical(false, x, y);
    t_.run(20);
    return true;
  }

  bool swipe(const Command& c) {
    long v[5] = {0, 0, 0, 0, 250};
    if (!coords(c, 0, c.args.size(), v)) return false;
    const uint32_t total = v[4] < 20 ? 20 : static_cast<uint32_t>(v[4]);
    const uint32_t steps = total / 20, stepMs = total / steps;
    setTouchLogical(true, static_cast<int>(v[0]), static_cast<int>(v[1]));
    t_.run(20);
    for (uint32_t i = 1; i <= steps; ++i) {
      setTouchLogical(true, static_cast<int>(v[0] + (v[2] - v[0]) * i / steps),
                      static_cast<int>(v[1] + (v[3] - v[1]) * i / steps));
      t_.run(stepMs);
    }
    setTouchLogical(false, static_cast<int>(v[2]), static_cast<int>(v[3]));
    t_.run(20);
    return true;
  }

  bool touchPrimitive(const Command& c) {
    long v[2];
    if (c.args[0] != "down" && c.args[0] != "move" && c.args[0] != "up") {
      return fatal(c, "usage: touch down|move|up x y");
    }
    if (!coords(c, 1, 2, v)) return false;
    setTouchLogical(c.args[0] != "up", static_cast<int>(v[0]), static_cast<int>(v[1]));
    return true;
  }

  // The X4 Pro wires only up, down, power and home; the other names do nothing on this board.
  void warnIfUnwired(const Command& c, Button b) {
    if (b == Button::Up || b == Button::Down || b == Button::Power || b == Button::Home) return;
    logLine((sc_.path + ":" + std::to_string(c.line) + ": warning: button '" + buttonName(b) +
             "' is not wired on the X4 Pro; it has no effect")
                .c_str());
  }

  bool press(const Command& c) {
    Button b;
    long ms = 120;
    if (!buttonFromName(c.args[0].c_str(), b)) return fatal(c, "unknown button '" + c.args[0] + "'");
    if (c.args.size() > 1 && !toLong(c.args[1], ms)) return fatal(c, "press ms must be a number");
    warnIfUnwired(c, b);
    setButton(b, true);
    t_.run(static_cast<uint32_t>(ms));
    setButton(b, false);
    t_.run(20);
    return true;
  }

  // ---- Link -----------------------------------------------------------------------------------
  bool recv(const Command& c) {
    std::vector<uint8_t> env;
    const std::string& kind = c.args[0];
    const std::string arg = afterWords(c.rest, 1);
    if (kind == "vector") {
      if (!vectorBytes(arg, env)) return fatal(c, "no vector '" + arg + "' in vectors.inc");
    } else if (kind == "hex") {
      if (!unhex(arg, env)) return fatal(c, "recv hex needs an even number of hex digits");
    } else if (kind == "cbor") {
      CValue val;
      std::string err;
      std::string text;
      if (!substVars(arg, false, text, err)) return fatal(c, err);
      if (!parseDiag(text, val, err)) return fatal(c, "bad CBOR: " + err);
      env = encodeCbor(val);
    } else {
      return fatal(c, "usage: recv vector|cbor|hex ...");
    }
    if (!wire_) return fatal(c, "recv needs `link script`");
    if (!wire_->inject(env)) return fatal(c, "this link cannot take an injected message (is it `link script`?)");
    return true;
  }

  void drainTx() {
    if (!wire_) return;
    for (const auto& raw : wire_->takeSent()) {
      CValue v;
      std::string err;
      if (decodeCbor(raw.data(), raw.size(), v, err))
        txLog_.push_back(std::move(v));
      else
        res_.failures.push_back("device sent an undecodable envelope: " + err);
    }
  }

  // ---- Conditions (expect, wait-until) --------------------------------------------------------
  struct Cond {
    std::vector<std::string> words;
    std::string rest;  // text after the first word
  };

  // True: the condition holds. `err` set: the condition itself is wrong. Otherwise `why` says
  // what was seen.
  bool holds(const Cond& cd, std::string& why, std::string& err) {
    const auto& w = cd.words;
    const std::string& kind = w[0];
    if (kind == "screen") {
      if (w.size() != 2) return err = "usage: screen <ActivityName>", false;
      const std::string top = t_.topActivity();
      why = "screen is '" + top + "', expected '" + w[1] + "'";
      return top == w[1];
    }
    if (kind == "link") {
      if (w.size() != 2 || (w[1] != "up" && w[1] != "searching")) return err = "usage: link up|searching", false;
      const int s = t_.linkState();
      why = std::string("link is ") + (s == 1 ? "up" : s == 0 ? "searching" : "not created") + ", expected " + w[1];
      return (w[1] == "up") == (s == 1) && s >= 0;
    }
    if (kind == "log") {
      if (w.size() != 2) return err = "usage: log \"text\"", false;
      why = "device log has no line containing \"" + w[1] + "\"";
      return logText().find(w[1]) != std::string::npos;
    }
    if (kind == "tx" || kind == "no-tx") return txCond(cd, kind == "no-tx", why, err);
    if (kind == "model") return modelCond(w, why, err);
    err = "unknown condition '" + kind + "'";
    return false;
  }

  bool txCond(const Cond& cd, bool negate, std::string& why, std::string& err) {
    if (cd.words.size() < 2) return err = "usage: tx <type> [{pattern}] [id $name]", false;
    const int type = typeId(cd.words[1]);
    if (type < 0) return err = "unknown message type '" + cd.words[1] + "'", false;
    std::string patText = afterWords(cd.rest, 1);
    // A trailing `id $name` binds the envelope id (key 1), e.g. a cmd to answer with `re`.
    std::string idVar;
    const size_t idAt = patText.rfind("id $");
    if (idAt != std::string::npos && (idAt == 0 || patText[idAt - 1] == ' ') &&
        patText.find_first_of(" }\"", idAt + 4) == std::string::npos) {
      idVar = patText.substr(idAt + 4);
      patText.erase(idAt);
      while (!patText.empty() && patText.back() == ' ') patText.pop_back();
    }
    CValue pattern;
    const bool hasPattern = !patText.empty();
    std::string patSubst;
    if (hasPattern && !substVars(patText, true, patSubst, err)) return false;
    if (hasPattern && !parseDiag(patSubst, pattern, err)) return err = "bad pattern: " + err, false;
    if (!wire_) return err = "no link to look at (link none)", false;
    drainTx();
    for (size_t i = txCursor_; i < txLog_.size(); ++i) {
      const CValue* t = mapGet(txLog_[i], 0);
      if (!t || t->kind != CValue::Kind::Int || t->i != type) continue;
      const CValue* body = mapGet(txLog_[i], 3);
      std::map<std::string, CValue> binds;
      if (hasPattern && (!body || !matchBind(pattern, *body, binds))) continue;
      if (negate) {
        why = "unexpected tx " + typeName(type) + ": " + clip(toDiag(txLog_[i]));
        return false;
      }
      if (!idVar.empty()) {
        if (const CValue* id = mapGet(txLog_[i], 1)) binds[idVar] = *id;
      }
      for (auto& b : binds) vars_[b.first] = b.second;
      txCursor_ = i + 1;
      return true;
    }
    if (negate) return true;
    why = "no tx '" + typeName(type) + "'" + (hasPattern ? " matching " + patSubst : std::string()) +
          "; seen since the last check: ";
    if (txCursor_ >= txLog_.size()) why += "nothing";
    for (size_t i = txCursor_; i < txLog_.size() && i < txCursor_ + 6; ++i) {
      why += (i > txCursor_ ? "; " : "") + clip(toDiag(txLog_[i]), 120);
    }
    return false;
  }

  // Replaces each `$name` (outside quotes) with its bound value. An unbound name is an error in
  // a message, and in a pattern becomes a capture marker that matchBind binds.
  bool substVars(const std::string& in, bool pattern, std::string& out, std::string& err) {
    out.clear();
    bool quoted = false;
    for (size_t i = 0; i < in.size(); ++i) {
      const char ch = in[i];
      if (ch == '"' && (i == 0 || in[i - 1] != '\\')) quoted = !quoted;
      if (quoted || ch != '$') {
        out += ch;
        continue;
      }
      size_t j = i + 1;
      while (j < in.size() && (isalnum(static_cast<unsigned char>(in[j])) || in[j] == '_')) ++j;
      const std::string name = in.substr(i + 1, j - i - 1);
      if (name.empty()) return err = "a `$` needs a name", false;
      const auto it = vars_.find(name);
      if (it != vars_.end()) {
        out += toDiag(it->second);
      } else if (pattern) {
        out += "\"" + std::string(CAPTURE) + name + "\"";
      } else {
        return err = "$" + name + " is not bound (bind it in an earlier `expect tx` pattern)", false;
      }
      i = j - 1;
    }
    return true;
  }

  static constexpr const char* CAPTURE = "\x01$";

  // matchSubset, plus capture markers: an unbound one takes the actual value, a repeated one must
  // equal its first value.
  static bool matchBind(const CValue& p, const CValue& a, std::map<std::string, CValue>& binds) {
    if (p.kind == CValue::Kind::Text && p.s.rfind(CAPTURE, 0) == 0) {
      const std::string name = p.s.substr(std::string(CAPTURE).size());
      const auto it = binds.find(name);
      if (it != binds.end()) return it->second.equals(a);
      binds[name] = a;
      return true;
    }
    if (p.kind == CValue::Kind::Map && a.kind == CValue::Kind::Map) {
      for (const auto& pk : p.pairs) {
        bool found = false;
        for (const auto& ak : a.pairs) {
          auto trial = binds;
          if (pk.first.equals(ak.first) && matchBind(pk.second, ak.second, trial)) {
            binds = std::move(trial);
            found = true;
            break;
          }
        }
        if (!found) return false;
      }
      return true;
    }
    if (p.kind == CValue::Kind::Array && a.kind == CValue::Kind::Array) {
      if (p.items.size() > a.items.size()) return false;
      for (size_t k = 0; k < p.items.size(); ++k) {
        if (!matchBind(p.items[k], a.items[k], binds)) return false;
      }
      return true;
    }
    return p.equals(a);
  }

  bool modelValue(const std::string& path, ModelValue& out, std::string& err) {
    const agentlink::Model* m = t_.model();
    auto num = [&](long n) { return out.isText = false, out.n = n, true; };
    auto text = [&](const std::string& s) { return out.isText = true, out.s = s, true; };
    if (path == "link.state") {
      const int s = t_.linkState();
      return text(s == 1 ? "up" : s == 0 ? "searching" : "none");
    }
    if (!m) return err = "no model yet (boot first)", false;
    if (path == "sessions.count") return num(static_cast<long>(m->sessionCount()));
    if (path == "attentions.count") return num(static_cast<long>(m->attentionCount()));
    if (path == "attentions.overflow") return num(m->attentionOverflow());
    const auto dot1 = path.find('.');
    const auto dot2 = dot1 == std::string::npos ? dot1 : path.find('.', dot1 + 1);
    long idx;
    if (dot2 == std::string::npos || !toLong(path.substr(dot1 + 1, dot2 - dot1 - 1), idx) || idx < 0) {
      return err = "unknown model path '" + path + "' (see sim/README.md)", false;
    }
    const std::string root = path.substr(0, dot1), field = path.substr(dot2 + 1);
    if (root == "sessions") {
      uint8_t order[agentlink::MAX_SESSIONS];
      const size_t count = m->ordered(order, agentlink::MAX_SESSIONS);
      if (static_cast<size_t>(idx) >= count) return err = path + ": only " + std::to_string(count) + " sessions", false;
      const agentlink::Session& s = m->session(order[idx]);  // display order, as the list shows them
      if (field == "sid") return num(s.sid);
      if (field == "state") return num(agentlink::shownState(s));
      if (field == "agent") return num(s.agent);
      if (field == "ctx") return num(s.ctx);
      if (field == "n") return num(s.n);
      if (field == "repo") return text(s.repo);
      if (field == "tool") return text(s.tool);
      if (field == "sum") return text(s.sum);
      if (field == "q") return text(s.q);
      if (field == "qd") return text(s.qd);
      if (field == "br") return text(s.br);
      if (field == "mdl") return text(s.mdl);
      if (field == "er") return text(s.er);
    } else if (root == "attentions") {
      if (static_cast<size_t>(idx) >= m->attentionCount()) {
        return err = path + ": only " + std::to_string(m->attentionCount()) + " attentions", false;
      }
      const agentlink::Attention& at = m->attention(idx);
      if (field == "rid") return num(at.rid);
      if (field == "sid") return num(at.sid);
      if (field == "kind") return num(at.kind);
      if (field == "questions") return num(at.questionCount);
      if (field == "opts") return num(at.optCount);
      if (field == "title") return text(at.title);
      if (field == "text") return text(at.text);
    }
    return err = "unknown model path '" + path + "' (see sim/README.md)", false;
  }

  bool modelCond(const std::vector<std::string>& w, std::string& why, std::string& err) {
    if (w.size() != 4) return err = "usage: model <path> <op> <value>", false;
    ModelValue mv;
    if (!modelValue(w[1], mv, err)) return false;
    const std::string& op = w[2];
    bool r;
    if (mv.isText) {
      if (op == "==")
        r = mv.s == w[3];
      else if (op == "!=")
        r = mv.s != w[3];
      else if (op == "contains")
        r = mv.s.find(w[3]) != std::string::npos;
      else
        return err = "text values take ==, != or contains", false;
      why = w[1] + " is \"" + mv.s + "\", expected " + op + " \"" + w[3] + "\"";
      return r;
    }
    long want;
    if (!toLong(w[3], want)) return err = "'" + w[3] + "' is not a number (" + w[1] + " is numeric)", false;
    if (op == "==")
      r = mv.n == want;
    else if (op == "!=")
      r = mv.n != want;
    else if (op == "<")
      r = mv.n < want;
    else if (op == "<=")
      r = mv.n <= want;
    else if (op == ">")
      r = mv.n > want;
    else if (op == ">=")
      r = mv.n >= want;
    else
      return err = "unknown operator '" + op + "'", false;
    why = w[1] + " is " + std::to_string(mv.n) + ", expected " + op + " " + w[3];
    return r;
  }

  std::string logText() {
    std::ifstream f(o_.logPath);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
  }

  static Cond condFrom(const std::string& text) {
    Cond cd;
    cd.words = tokenize(text);
    cd.rest = afterWords(text, 1);
    return cd;
  }

  bool expect(const Command& c) {
    const Cond cd = condFrom(c.rest);
    if (cd.words[0] == "hook") return expectHook(c);
    std::string why, err;
    if (holds(cd, why, err)) return true;
    if (!err.empty()) return fatal(c, "expect " + cd.words[0] + ": " + err);
    fail(c, "expect " + cd.words[0] + ": " + why);
    return true;
  }

  bool waitUntil(const Command& c) {
    std::string text = c.rest;
    long timeout = 5000;
    const auto words = tokenize(text);
    if (words.size() >= 3 && words[words.size() - 2] == "timeout") {
      if (!toLong(words.back(), timeout)) return fatal(c, "timeout needs a number of ms");
      text = text.substr(0, text.rfind("timeout"));
    }
    const Cond cd = condFrom(text);
    const uint32_t deadline = nowMs() + static_cast<uint32_t>(timeout);
    for (;;) {
      std::string why, err;
      if (holds(cd, why, err)) return true;
      if (!err.empty()) return fatal(c, "wait-until " + cd.words[0] + ": " + err);
      if (static_cast<int32_t>(nowMs() - deadline) >= 0) {
        fail(c, "wait-until timed out after " + std::to_string(timeout) + " ms: " + why);
        return true;
      }
      t_.run(50);
    }
  }

  // ---- Real daemon (link daemon) --------------------------------------------------------------
  bool daemonCmd(const Command& c) {
    if (c.args[0] != "start") return fatal(c, "usage: daemon start");
    if (!daemon_) return fatal(c, "daemon commands need `link daemon`");
    std::string err;
    if (!daemon_->start(err)) return fatal(c, "daemon did not start: " + err);
    return true;
  }

  bool hook(const Command& c) {
    if (!daemon_) return fatal(c, "hook needs `link daemon`");
    const std::string id = c.args[0], event = c.args[1];
    const bool tty = c.args.size() > 2 && c.args[2] == "tty";
    std::string json = afterWords(c.rest, tty ? 3 : 2);
    if (!json.empty() && json[0] == '@') {
      const fs::path file = fs::path(sc_.path).parent_path() / json.substr(1);
      std::ifstream f(file);
      if (!f) return fatal(c, "cannot read " + file.string());
      std::stringstream ss;
      ss << f.rdbuf();
      json = ss.str();
    }
    hooks_[id] = daemon_->hook(event, json, tty);
    return true;
  }

  bool findHook(const Command& c, const std::string& id, int& handle) {
    const auto it = hooks_.find(id);
    if (it == hooks_.end()) return fatal(c, "no hook '" + id + "' was started"), false;
    handle = it->second;
    return true;
  }

  bool waitHook(const Command& c) {
    int h;
    long timeout = 10000;
    if (!daemon_) return fatal(c, "wait-hook needs `link daemon`");
    if (!findHook(c, c.args[0], h)) return false;
    if (c.args.size() > 1 && !toLong(c.args[1], timeout)) return fatal(c, "timeout must be a number of ms");
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout);
    while (!daemon_->hookDone(h)) {
      if (std::chrono::steady_clock::now() >= end) {
        fail(c, "hook '" + c.args[0] + "' still running after " + std::to_string(timeout) + " ms");
        return true;
      }
      t_.run(20);  // keep the device alive while the hook waits for it
    }
    return true;
  }

  bool expectHook(const Command& c) {
    // expect hook <id> exit <n> [stdout contains "text"]
    const auto w = tokenize(c.rest);
    long code;
    if (!daemon_) return fatal(c, "expect hook needs `link daemon`");
    if (w.size() < 4 || w[2] != "exit" || !toLong(w[3], code) || (w.size() != 4 && w.size() != 7) ||
        (w.size() == 7 && (w[4] != "stdout" || w[5] != "contains"))) {
      return fatal(c, "usage: expect hook <id> exit <n> [stdout contains \"text\"]");
    }
    int h;
    if (!findHook(c, w[1], h)) return false;
    if (!daemon_->hookDone(h)) {
      fail(c, "hook '" + w[1] + "' has not exited yet");
      return true;
    }
    if (daemon_->hookExit(h) != code) {
      fail(c, "hook '" + w[1] + "' exited " + std::to_string(daemon_->hookExit(h)) + ", expected " + w[3]);
    }
    if (w.size() == 7 && daemon_->hookStdout(h).find(w[6]) == std::string::npos) {
      fail(c, "hook '" + w[1] + "' stdout lacks \"" + w[6] + "\": " + clip(daemon_->hookStdout(h)));
    }
    return true;
  }

  // ---- Screenshots ----------------------------------------------------------------------------
  bool shot(const Command& c) {
    const std::string& name = c.args[0];
    for (const char ch : name) {
      if (!isalnum(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') {
        return fatal(c, "shot name may use letters, digits, _ and - only");
      }
    }
    std::string gray;
    int w, h;
    if (!t_.screen(gray, w, h)) return fatal(c, "shot '" + name + "': no frame has been painted yet");
    const BitImage img = toBitImage(gray, w, h);
    std::error_code ec;
    fs::create_directories(o_.outDir, ec);
    const fs::path png = fs::path(o_.outDir) / (name + ".png");
    std::string err;
    if (!writeBitPng(png.string(), img, err)) return fatal(c, err);

    ShotResult sr;
    sr.name = name;
    const fs::path golden = fs::path(o_.goldenRoot) / o_.name / (name + ".png");
    BitImage want;
    const bool exists = fs::exists(golden);
    if (o_.update) {
      fs::create_directories(golden.parent_path(), ec);
      if (!writeBitPng(golden.string(), img, err)) return fatal(c, err);
      sr.status = exists ? "updated" : "new";
    } else if (!exists) {
      sr.status = "missing";
      fail(c, "shot '" + name + "': no golden at " + golden.string() + " (run with --update, then review the PNG)");
    } else if (!readBitPng(golden.string(), want, err)) {
      sr.status = "mismatch";
      fail(c, "shot '" + name + "': " + err);
    } else {
      const DiffResult d = diffImages(want, img);
      sr.diffPixels = d.changed;
      if (d.changed == 0) {
        sr.status = "match";
      } else {
        sr.status = "mismatch";
        writeDiffPng((fs::path(o_.outDir) / (name + ".diff.png")).string(), want, img, err);
        fail(c, "shot '" + name + "': " +
                    (d.sizeMismatch ? "size differs from the golden"
                                    : std::to_string(d.changed) + " pixels differ from the golden") +
                    " (see " + name + ".diff.png)");
      }
    }
    res_.shots.push_back(sr);
    return true;
  }

  const Scenario& sc_;
  Target& t_;
  Wire* wire_;
  DaemonControl* daemon_;
  RunOptions o_;
  RunResult res_;
  std::vector<CValue> txLog_;
  size_t txCursor_ = 0;
  std::map<std::string, CValue> vars_;  // `$name` captures from expect tx
  std::map<std::string, int> hooks_;
};

std::string jsonString(const std::string& s) {
  std::string o = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\')
      o += std::string("\\") + c;
    else if (c == '\n')
      o += "\\n";
    else if (static_cast<unsigned char>(c) < 0x20)
      o += ' ';
    else
      o += c;
  }
  return o + "\"";
}

}  // namespace

RunResult runScenario(const Scenario& scenario, Target& target, Wire* wire, DaemonControl* daemon,
                      const RunOptions& opts) {
  Interp in(scenario, target, wire, daemon, opts);
  return in.run();
}

std::string resultJson(const RunResult& r) {
  std::string o =
      "{\n  \"name\": " + jsonString(r.name) + ",\n  \"ok\": " + (r.ok ? "true" : "false") + ",\n  \"failures\": [";
  for (size_t i = 0; i < r.failures.size(); ++i) o += (i ? ", " : "") + jsonString(r.failures[i]);
  o += "],\n  \"shots\": [";
  for (size_t i = 0; i < r.shots.size(); ++i) {
    o += std::string(i ? ", " : "") + "{\"name\": " + jsonString(r.shots[i].name) +
         ", \"status\": " + jsonString(r.shots[i].status) +
         ", \"diff_pixels\": " + std::to_string(r.shots[i].diffPixels) + "}";
  }
  o += "],\n  \"frames\": " + std::to_string(r.frames) + ",\n  \"duration_ms\": " + std::to_string(r.durationMs) +
       "\n}\n";
  return o;
}

}  // namespace sim
