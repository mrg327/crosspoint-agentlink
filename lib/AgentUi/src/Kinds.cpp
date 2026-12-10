#include "AgentUi/Kinds.h"

#include <cstddef>
#include <cstring>

namespace agentui {

namespace {

char lower(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool equalsNoCase(const char* a, const char* b) {
  for (; *a && *b; ++a, ++b) {
    if (lower(*a) != lower(*b)) return false;
  }
  return *a == *b;
}

bool startsWithNoCase(const char* s, const char* prefix) {
  for (; *prefix; ++s, ++prefix) {
    if (!*s || lower(*s) != lower(*prefix)) return false;
  }
  return true;
}

bool endsWithNoCase(const char* s, const char* suffix) {
  const size_t n = strlen(s);
  const size_t m = strlen(suffix);
  return n >= m && equalsNoCase(s + n - m, suffix);
}

bool inList(const char* name, const char* const* list, const size_t count) {
  for (size_t i = 0; i < count; ++i) {
    if (equalsNoCase(name, list[i])) return true;
  }
  return false;
}

// `word` at the start of `command`, followed by the end or a space.
bool commandIs(const char* command, const char* word) {
  while (*command == ' ') ++command;
  if (!startsWithNoCase(command, word)) return false;
  const char next = command[strlen(word)];
  return next == '\0' || next == ' ' || next == '\t';
}

bool containsNoCase(const char* s, const char* needle) {
  for (; *s; ++s) {
    if (startsWithNoCase(s, needle)) return true;
  }
  return false;
}

constexpr const char* READ[] = {"view", "read", "read_file", "notebookread"};
constexpr const char* EDIT[] = {"edit", "create", "write", "multiedit", "notebookedit", "apply_patch"};
constexpr const char* SHELL[] = {"bash",      "powershell", "write_bash", "read_bash",
                                 "stop_bash", "bashoutput", "killshell"};
constexpr const char* SEARCH[] = {"grep", "glob", "ls", "lsp"};
constexpr const char* WEB[] = {"web_fetch", "webfetch", "websearch", "web_search"};
constexpr const char* AGENT[] = {"task", "agent", "read_agent", "write_agent", "list_agents"};
constexpr const char* ASK[] = {"ask_user", "askuserquestion"};
constexpr const char* PLAN[] = {"todowrite", "sql", "update_todo", "report_intent", "exitplanmode", "enterplanmode"};
// The common test runners, as the start of a command. The daemon's own list (core
// agentlink-core turn.rs) is longer and decides the kinds in a graph; this one is for a request's
// command, which the reader sees before the daemon has a graph node for it.
constexpr const char* TEST_RUNNERS[] = {"cargo test",
                                        "cargo nextest",
                                        "pytest",
                                        "python -m pytest",
                                        "python3 -m pytest",
                                        "uv run pytest",
                                        "npm test",
                                        "npm run test",
                                        "pnpm test",
                                        "yarn test",
                                        "bun test",
                                        "npx vitest",
                                        "npx jest",
                                        "jest",
                                        "vitest",
                                        "go test",
                                        "ctest",
                                        "make test",
                                        "make check",
                                        "tox",
                                        "dotnet test",
                                        "mvn test",
                                        "gradle test",
                                        "./gradlew test",
                                        "rspec",
                                        "phpunit",
                                        "deno test",
                                        "swift test"};

#define AGENTUI_IN(name, list) inList(name, list, sizeof(list) / sizeof(list[0]))

}  // namespace

uint8_t toolKind(const char* toolName, const char* command) {
  if (!toolName || !*toolName) return KIND_OTHER;
  if (startsWithNoCase(toolName, "mcp__")) return KIND_MCP;
  if (AGENTUI_IN(toolName, SHELL)) {
    if (command) {
      if (commandIs(command, "git") || commandIs(command, "gh")) return KIND_GIT;
      for (const char* runner : TEST_RUNNERS) {
        const char* c = command;
        while (*c == ' ') ++c;
        if (startsWithNoCase(c, runner)) return KIND_TEST;
      }
    }
    return KIND_SHELL;
  }
  if (AGENTUI_IN(toolName, READ)) return KIND_READ;
  if (AGENTUI_IN(toolName, EDIT)) return KIND_EDIT;
  if (AGENTUI_IN(toolName, SEARCH) || endsWithNoCase(toolName, "code_search")) return KIND_SEARCH;
  if (AGENTUI_IN(toolName, WEB)) return KIND_WEB;
  if (AGENTUI_IN(toolName, AGENT)) return KIND_AGENT;
  if (AGENTUI_IN(toolName, ASK)) return KIND_ASK;
  if (AGENTUI_IN(toolName, PLAN)) return KIND_PLAN;
  // Copilot CLI names an MCP tool "<server>-<tool>".
  if (containsNoCase(toolName, "-")) return KIND_MCP;
  return KIND_OTHER;
}

#undef AGENTUI_IN

Look sessionLook(const uint8_t state, const bool waiting, const bool asks) {
  if (waiting) return asks ? Look::Asks : Look::NeedsYou;
  switch (state) {
    case AL_SESS_STATE_INPUT:
      return Look::NeedsYou;
    case AL_SESS_STATE_ERROR:
      return Look::Failed;
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_START:
      return Look::Working;
    case AL_SESS_STATE_DONE:
      return Look::Done;
    default:
      return Look::Idle;
  }
}

State stateOf(const Look look) {
  switch (look) {
    case Look::NeedsYou:
    case Look::Asks:
      return State::Wait;
    case Look::Working:
      return State::Work;
    case Look::Done:
      return State::Done;
    case Look::Failed:
      return State::Error;
    default:
      return State::Idle;
  }
}

const agentglyph::Glyph* modeGlyph(const uint8_t permMode) {
  switch (permMode) {
    case AL_PERM_MODE_PLAN:
      return &agentglyph::plan20;
    case AL_PERM_MODE_ACCEPT_EDITS:
      return &agentglyph::accept20;
    case AL_PERM_MODE_AUTO:
    case AL_PERM_MODE_DONT_ASK:
      return &agentglyph::bolt20;
    case AL_PERM_MODE_BYPASS:
      return &agentglyph::warn20;
    default:
      return nullptr;
  }
}

}  // namespace agentui
