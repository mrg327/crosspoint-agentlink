#include "Scenario.h"

#include <cctype>
#include <fstream>
#include <sstream>

namespace sim {

namespace {

struct Spec {
  const char* name;
  size_t minArgs;
  size_t maxArgs;  // SIZE_MAX: any
};

constexpr size_t ANY = static_cast<size_t>(-1);
const Spec SPECS[] = {
    {"link", 1, 1},      {"boot", 0, 0},      {"run", 1, 1},        {"tap", 2, 2},
    {"hold", 3, 3},      {"swipe", 4, 5},     {"touch", 3, 3},      {"press", 1, 2},
    {"button", 2, 2},    {"usb", 1, 1},       {"recv", 1, ANY},     {"expect", 1, ANY},
    {"shot", 1, 1},      {"daemon", 1, 1},    {"hook", 3, ANY},     {"wait-hook", 1, 2},
    {"wait-until", 1, ANY},
};

bool isSpace(char c) { return isspace(static_cast<unsigned char>(c)); }

// Cuts a trailing comment: `#` at the start of a word, outside double quotes.
std::string stripComment(const std::string& line) {
  bool quoted = false;
  for (size_t i = 0; i < line.size(); ++i) {
    if (line[i] == '\\' && quoted) ++i;
    else if (line[i] == '"') quoted = !quoted;
    else if (line[i] == '#' && !quoted && (i == 0 || isSpace(line[i - 1]))) return line.substr(0, i);
  }
  return line;
}

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && isSpace(s[a])) ++a;
  while (b > a && isSpace(s[b - 1])) --b;
  return s.substr(a, b - a);
}

}  // namespace

std::vector<std::string> tokenize(const std::string& text) {
  std::vector<std::string> words;
  std::string cur;
  bool inWord = false, quoted = false;
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (quoted && c == '\\' && i + 1 < text.size()) {
      cur += text[++i];
    } else if (c == '"') {
      quoted = !quoted;
      inWord = true;
    } else if (!quoted && isSpace(c)) {
      if (inWord) words.push_back(cur);
      cur.clear();
      inWord = false;
    } else {
      cur += c;
      inWord = true;
    }
  }
  if (inWord) words.push_back(cur);
  return words;
}

std::string afterWords(const std::string& text, size_t n) {
  size_t p = 0;
  for (size_t k = 0; k < n; ++k) {
    while (p < text.size() && isSpace(text[p])) ++p;
    while (p < text.size() && !isSpace(text[p])) ++p;
  }
  return trim(text.substr(p));
}

bool parseScenarioText(const std::string& text, const std::string& path, Scenario& out,
                       std::vector<std::string>& errors) {
  out = Scenario();
  out.path = path;
  std::istringstream in(text);
  std::string raw;
  const size_t errorsBefore = errors.size();
  for (int line = 1; std::getline(in, raw); ++line) {
    const std::string body = trim(stripComment(raw));
    if (body.empty()) continue;
    Command c;
    c.line = line;
    const auto words = tokenize(body);
    c.name = words[0];
    c.rest = afterWords(body, 1);
    c.args.assign(words.begin() + 1, words.end());
    const Spec* spec = nullptr;
    for (const auto& s : SPECS) {
      if (c.name == s.name) spec = &s;
    }
    const std::string where = path + ":" + std::to_string(line) + ": ";
    if (!spec) {
      errors.push_back(where + "unknown command '" + c.name + "'");
      continue;
    }
    if (c.args.size() < spec->minArgs || c.args.size() > spec->maxArgs) {
      errors.push_back(where + "wrong number of arguments for '" + c.name + "'");
      continue;
    }
    if (c.name == "link") {
      if (c.args[0] != "script" && c.args[0] != "daemon" && c.args[0] != "none") {
        errors.push_back(where + "link must be script, daemon or none");
        continue;
      }
      out.linkMode = c.args[0];
    }
    out.commands.push_back(std::move(c));
  }
  return errors.size() == errorsBefore;
}

bool parseScenario(const std::string& path, Scenario& out, std::vector<std::string>& errors) {
  std::ifstream f(path);
  if (!f) {
    errors.push_back(path + ": cannot open scenario");
    return false;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  return parseScenarioText(ss.str(), path, out, errors);
}

}  // namespace sim
