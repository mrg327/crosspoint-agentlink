#include <AgentUi/Kinds.h>
#include <gtest/gtest.h>

using namespace agentui;

TEST(Kinds, ToolNames) {
  EXPECT_EQ(toolKind("Read"), KIND_READ);
  EXPECT_EQ(toolKind("view"), KIND_READ);
  EXPECT_EQ(toolKind("MultiEdit"), KIND_EDIT);
  EXPECT_EQ(toolKind("apply_patch"), KIND_EDIT);
  EXPECT_EQ(toolKind("Bash"), KIND_SHELL);
  EXPECT_EQ(toolKind("Grep"), KIND_SEARCH);
  EXPECT_EQ(toolKind("semantic_code_search"), KIND_SEARCH);
  EXPECT_EQ(toolKind("WebFetch"), KIND_WEB);
  EXPECT_EQ(toolKind("Task"), KIND_AGENT);
  EXPECT_EQ(toolKind("AskUserQuestion"), KIND_ASK);
  EXPECT_EQ(toolKind("ExitPlanMode"), KIND_PLAN);
  EXPECT_EQ(toolKind("TodoWrite"), KIND_PLAN);
  EXPECT_EQ(toolKind("mcp__github__create_issue"), KIND_MCP);
  EXPECT_EQ(toolKind("github-create_issue"), KIND_MCP);
  EXPECT_EQ(toolKind("Frobnicate"), KIND_OTHER);
  EXPECT_EQ(toolKind(""), KIND_OTHER);
  EXPECT_EQ(toolKind(nullptr), KIND_OTHER);
}

TEST(Kinds, ShellCommands) {
  EXPECT_EQ(toolKind("Bash", "git status"), KIND_GIT);
  EXPECT_EQ(toolKind("bash", "  gh pr view 12"), KIND_GIT);
  EXPECT_EQ(toolKind("Bash", "github-cli"), KIND_SHELL);
  EXPECT_EQ(toolKind("Bash", "cargo test --workspace"), KIND_TEST);
  EXPECT_EQ(toolKind("Bash", "pytest -x"), KIND_TEST);
  EXPECT_EQ(toolKind("Bash", "ls -la"), KIND_SHELL);
  EXPECT_EQ(toolKind("Read", "git status"), KIND_READ);
}

TEST(Kinds, GlyphsPerKindAndSize) {
  EXPECT_EQ(&kindGlyph<32>(KIND_EDIT), &agentglyph::edit32);
  EXPECT_EQ(&kindGlyph<24>(KIND_MCP), &agentglyph::mcp24);
  EXPECT_EQ(&kindGlyph<24>(KIND_GIT), &agentglyph::git24);
  EXPECT_EQ(&kindGlyph<24>(200), &agentglyph::other24);
  for (uint8_t k = 0; k < KIND_COUNT; ++k) {
    EXPECT_EQ(kindGlyph<32>(k).size, 32);
    EXPECT_EQ(kindGlyph<24>(k).size, 24);
    for (uint8_t j = 0; j < k; ++j) EXPECT_NE(&kindGlyph<24>(k), &kindGlyph<24>(j));
  }
}

TEST(Kinds, ModeMarks) {
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_DEFAULT), nullptr);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_PLAN), &agentglyph::plan24);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_ACCEPT_EDITS), &agentglyph::accept24);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_AUTO), &agentglyph::bolt24);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_DONT_ASK), &agentglyph::bolt24);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_BYPASS), &agentglyph::warn24);
}

TEST(Kinds, FiveStates) {
  // A waiting question is "needs you": the kind glyph beside it says it is a question.
  EXPECT_EQ(sessionState(AL_SESS_STATE_WORK, true), State::Wait);
  // Input with no attention held: the clear already ran (answered, expired, handed to the PC); the
  // turn stays live, not a stale "!" (issue: the mark outlived the request).
  EXPECT_EQ(sessionState(AL_SESS_STATE_INPUT, false), State::Work);
  EXPECT_EQ(sessionState(AL_SESS_STATE_INPUT, true), State::Wait);
  EXPECT_EQ(sessionState(AL_SESS_STATE_START, false), State::Work);
  EXPECT_EQ(sessionState(AL_SESS_STATE_WORK, false), State::Work);
  EXPECT_EQ(sessionState(AL_SESS_STATE_ERROR, false), State::Error);
  EXPECT_EQ(sessionState(AL_SESS_STATE_DONE, false), State::Done);
  EXPECT_EQ(sessionState(AL_SESS_STATE_IDLE, false), State::Idle);
  EXPECT_EQ(&stateGlyph<16>(State::Wait), &agentglyph::wait16);
  EXPECT_EQ(&stateGlyph<24>(State::Done), &agentglyph::done24);
  EXPECT_EQ(&stateGlyph<32>(State::Work), &agentglyph::work32);
  EXPECT_EQ(&stateGlyph<48>(State::Error), &agentglyph::error48);
  const State all[] = {State::Idle, State::Work, State::Done, State::Wait, State::Error};
  for (const State s : all) {
    EXPECT_EQ(stateGlyph<16>(s).size, 16);
    EXPECT_EQ(stateGlyph<24>(s).size, 24);
    EXPECT_EQ(stateGlyph<32>(s).size, 32);
    EXPECT_EQ(stateGlyph<48>(s).size, 48);
  }
}
