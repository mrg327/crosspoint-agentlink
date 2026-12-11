#pragma once
// The scenario file: one command per line, `#` starts a comment. See sim/README.md.

#include <string>
#include <vector>

namespace sim {

struct Command {
  int line = 0;
  std::string name;
  std::vector<std::string> args;  // split on spaces; "double quotes" keep spaces together
  std::string rest;               // the text after the command word, as written
};

struct Scenario {
  std::string path;
  std::string linkMode = "script";  // script | daemon | none
  std::vector<Command> commands;
};

// Splits a line into words (quotes removed). Used for command lines and conditions.
std::vector<std::string> tokenize(const std::string& text);
// The text after the first `n` words of `text`, trimmed.
std::string afterWords(const std::string& text, size_t n);

// Reads and checks a scenario (known commands, argument counts). Errors are "file:line: message".
bool parseScenario(const std::string& path, Scenario& out, std::vector<std::string>& errors);
bool parseScenarioText(const std::string& text, const std::string& path, Scenario& out,
                       std::vector<std::string>& errors);

}  // namespace sim
