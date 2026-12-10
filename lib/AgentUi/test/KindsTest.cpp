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
  EXPECT_EQ(&kindGlyph<36>(KIND_EDIT), &agentglyph::edit36);
  EXPECT_EQ(&kindGlyph<28>(KIND_MCP), &agentglyph::mcp28);
  EXPECT_EQ(&kindGlyph<20>(KIND_GIT), &agentglyph::git20);
  EXPECT_EQ(&kindGlyph<20>(200), &agentglyph::other20);
  for (uint8_t k = 0; k < KIND_COUNT; ++k) {
    EXPECT_EQ(kindGlyph<36>(k).size, 36);
    EXPECT_EQ(kindGlyph<28>(k).size, 28);
    EXPECT_EQ(kindGlyph<20>(k).size, 20);
    for (uint8_t j = 0; j < k; ++j) EXPECT_NE(&kindGlyph<20>(k), &kindGlyph<20>(j));
  }
}

TEST(Kinds, SessionLooks) {
  EXPECT_EQ(sessionLook(AL_SESS_STATE_WORK, true, false), Look::NeedsYou);
  EXPECT_EQ(sessionLook(AL_SESS_STATE_WORK, true, true), Look::Asks);
  EXPECT_EQ(sessionLook(AL_SESS_STATE_INPUT, false, false), Look::NeedsYou);
  EXPECT_EQ(sessionLook(AL_SESS_STATE_START, false, false), Look::Working);
  EXPECT_EQ(sessionLook(AL_SESS_STATE_ERROR, false, false), Look::Failed);
  EXPECT_EQ(sessionLook(AL_SESS_STATE_DONE, false, false), Look::Done);
  EXPECT_EQ(sessionLook(AL_SESS_STATE_IDLE, false, false), Look::Idle);
  EXPECT_EQ(&lookGlyph<52>(Look::NeedsYou), &agentglyph::wait52);
  EXPECT_EQ(&lookGlyph<28>(Look::Asks), &agentglyph::question28);
  EXPECT_EQ(&lookGlyph<44>(Look::Failed), &agentglyph::error44);
  EXPECT_EQ(lookGlyph<36>(Look::Idle).size, 36);
}

TEST(Kinds, ModesAndAgents) {
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_DEFAULT), nullptr);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_PLAN), &agentglyph::plan20);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_ACCEPT_EDITS), &agentglyph::accept20);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_AUTO), &agentglyph::bolt20);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_DONT_ASK), &agentglyph::bolt20);
  EXPECT_EQ(modeGlyph(AL_PERM_MODE_BYPASS), &agentglyph::warn20);
  EXPECT_EQ(&agentGlyph<28>(AL_AGENT_CLAUDE), &agentglyph::spark28);
  EXPECT_EQ(&agentGlyph<20>(AL_AGENT_COPILOT), &agentglyph::bot20);
}

TEST(Kinds, FiveStatesForTheRebuiltScreens) {
  // A waiting question is "needs you": the kind glyph beside it says it is a question.
  EXPECT_EQ(stateOf(Look::NeedsYou), State::Wait);
  EXPECT_EQ(stateOf(Look::Asks), State::Wait);
  EXPECT_EQ(stateOf(Look::Working), State::Work);
  EXPECT_EQ(stateOf(Look::Done), State::Done);
  EXPECT_EQ(stateOf(Look::Failed), State::Error);
  EXPECT_EQ(stateOf(Look::Idle), State::Idle);
  EXPECT_EQ(&stateGlyph<16>(State::Wait), &agentglyph::wait16);
  EXPECT_EQ(&stateGlyph<24>(State::Done), &agentglyph::done24);
  EXPECT_EQ(&stateGlyph<32>(State::Work), &agentglyph::work32);
  EXPECT_EQ(&stateGlyph<48>(State::Error), &agentglyph::error48);
  EXPECT_EQ(&stateGlyph<52>(State::Idle), &agentglyph::idle52);
  const State all[] = {State::Idle, State::Work, State::Done, State::Wait, State::Error};
  for (const State s : all) {
    EXPECT_EQ(stateGlyph<16>(s).size, 16);
    EXPECT_EQ(stateGlyph<24>(s).size, 24);
    EXPECT_EQ(stateGlyph<32>(s).size, 32);
    EXPECT_EQ(stateGlyph<48>(s).size, 48);
    EXPECT_EQ(stateGlyph<28>(s).size, 28);
  }
}
