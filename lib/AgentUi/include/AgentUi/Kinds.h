#pragma once

#include <AgentLink/agentlink_names.h>

#include <cstdint>

#include "Glyphs.h"

// What a thing is, as a glyph. The lookups are templates on the pixel size, so a size nobody
// draws is never linked (PLAN 6.4).
namespace agentui {

// Call kinds, numbered as the daemon's graph numbers them (core docs/design/GRAPH.md, section 1).
enum CallKind : uint8_t {
  KIND_OTHER = 0,
  KIND_READ = 1,
  KIND_EDIT = 2,
  KIND_SHELL = 3,
  KIND_SEARCH = 4,
  KIND_WEB = 5,
  KIND_AGENT = 6,
  KIND_ASK = 7,
  KIND_PLAN = 8,
  KIND_GIT = 9,
  KIND_TEST = 10,
  KIND_MCP = 11,
};
constexpr uint8_t KIND_COUNT = 12;

// The kind of a tool call from its name, compared without case, as the daemon decides it. For a
// shell call, `command` (may be null) tells git and test runs apart.
uint8_t toolKind(const char* toolName, const char* command = nullptr);

// A call kind's glyph at 36, 32, 28, 24 or 20 px.
template <int PX>
const agentglyph::Glyph& kindGlyph(const uint8_t kind) {
  static_assert(PX == 36 || PX == 32 || PX == 28 || PX == 24 || PX == 20,
                "call kinds come at 36, 32, 28, 24 and 20 px");
  using namespace agentglyph;
  if constexpr (PX == 36) {
    switch (kind) {
      case KIND_READ:
        return read36;
      case KIND_EDIT:
        return edit36;
      case KIND_SHELL:
        return run36;
      case KIND_SEARCH:
        return search36;
      case KIND_WEB:
        return web36;
      case KIND_AGENT:
        return agent36;
      case KIND_ASK:
        return question36;
      case KIND_PLAN:
        return plan36;
      case KIND_GIT:
        return git36;
      case KIND_TEST:
        return tests36;
      case KIND_MCP:
        return mcp36;
      default:
        return other36;
    }
  } else if constexpr (PX == 28) {
    switch (kind) {
      case KIND_READ:
        return read28;
      case KIND_EDIT:
        return edit28;
      case KIND_SHELL:
        return run28;
      case KIND_SEARCH:
        return search28;
      case KIND_WEB:
        return web28;
      case KIND_AGENT:
        return agent28;
      case KIND_ASK:
        return question28;
      case KIND_PLAN:
        return plan28;
      case KIND_GIT:
        return git28;
      case KIND_TEST:
        return tests28;
      case KIND_MCP:
        return mcp28;
      default:
        return other28;
    }
  } else if constexpr (PX == 32) {
    switch (kind) {
      case KIND_READ:
        return read32;
      case KIND_EDIT:
        return edit32;
      case KIND_SHELL:
        return run32;
      case KIND_SEARCH:
        return search32;
      case KIND_WEB:
        return web32;
      case KIND_AGENT:
        return agent32;
      case KIND_ASK:
        return question32;
      case KIND_PLAN:
        return plan32;
      case KIND_GIT:
        return git32;
      case KIND_TEST:
        return tests32;
      case KIND_MCP:
        return mcp32;
      default:
        return other32;
    }
  } else if constexpr (PX == 24) {
    switch (kind) {
      case KIND_READ:
        return read24;
      case KIND_EDIT:
        return edit24;
      case KIND_SHELL:
        return run24;
      case KIND_SEARCH:
        return search24;
      case KIND_WEB:
        return web24;
      case KIND_AGENT:
        return agent24;
      case KIND_ASK:
        return question24;
      case KIND_PLAN:
        return plan24;
      case KIND_GIT:
        return git24;
      case KIND_TEST:
        return tests24;
      case KIND_MCP:
        return mcp24;
      default:
        return other24;
    }
  } else {
    switch (kind) {
      case KIND_READ:
        return read20;
      case KIND_EDIT:
        return edit20;
      case KIND_SHELL:
        return run20;
      case KIND_SEARCH:
        return search20;
      case KIND_WEB:
        return web20;
      case KIND_AGENT:
        return agent20;
      case KIND_ASK:
        return question20;
      case KIND_PLAN:
        return plan20;
      case KIND_GIT:
        return git20;
      case KIND_TEST:
        return tests20;
      case KIND_MCP:
        return mcp20;
      default:
        return other20;
    }
  }
}

// What a session's state glyph shows. `waiting`: a request of the session waits; `asks`: that
// request is a question rather than an approval.
enum class Look : uint8_t { NeedsYou, Asks, Working, Done, Failed, Idle };
Look sessionLook(uint8_t state, bool waiting, bool asks);

// A look's glyph at 52, 44, 36 or 28 px.
template <int PX>
const agentglyph::Glyph& lookGlyph(const Look look) {
  static_assert(PX == 52 || PX == 44 || PX == 36 || PX == 28, "states come at 52, 44, 36 and 28 px");
  using namespace agentglyph;
#define AGENTUI_LOOK(px)   \
  switch (look) {          \
    case Look::NeedsYou:   \
      return wait##px;     \
    case Look::Asks:       \
      return question##px; \
    case Look::Working:    \
      return work##px;     \
    case Look::Done:       \
      return done##px;     \
    case Look::Failed:     \
      return error##px;    \
    default:               \
      return idle##px;     \
  }
  if constexpr (PX == 52) {
    AGENTUI_LOOK(52)
  } else if constexpr (PX == 44) {
    AGENTUI_LOOK(44)
  } else if constexpr (PX == 36) {
    AGENTUI_LOOK(36)
  } else {
    AGENTUI_LOOK(28)
  }
#undef AGENTUI_LOOK
}

// The second pass's five states (REFINE.md 4.4), one ink family at every size: a ring (Idle), a
// ring with its right half filled (Work), a ring with a check (Done), a solid disc with a paper bang
// (Wait: needs you) and one with a paper cross (Error). A waiting question is Wait: the kind glyph
// beside it says it is a question. The rebuilt screens use these; the first-pass screens keep
// Look and lookGlyph() until they are rebuilt.
enum class State : uint8_t { Idle, Work, Done, Wait, Error };
State stateOf(Look look);

// A state's glyph at 16 (the pips), 24, 32 or 48 px, or at a first-pass size (28, 36, 44, 52).
template <int PX>
const agentglyph::Glyph& stateGlyph(const State state) {
  static_assert(PX == 16 || PX == 24 || PX == 32 || PX == 48 || PX == 28 || PX == 36 || PX == 44 || PX == 52,
                "states come at 16, 24, 32 and 48 px, and at the first pass's 28, 36, 44 and 52");
  using namespace agentglyph;
#define AGENTUI_STATE(px) \
  switch (state) {        \
    case State::Work:     \
      return work##px;    \
    case State::Done:     \
      return done##px;    \
    case State::Wait:     \
      return wait##px;    \
    case State::Error:    \
      return error##px;   \
    default:              \
      return idle##px;    \
  }
  if constexpr (PX == 16) {
    AGENTUI_STATE(16)
  } else if constexpr (PX == 24) {
    AGENTUI_STATE(24)
  } else if constexpr (PX == 32) {
    AGENTUI_STATE(32)
  } else if constexpr (PX == 48) {
    AGENTUI_STATE(48)
  } else if constexpr (PX == 28) {
    AGENTUI_STATE(28)
  } else if constexpr (PX == 36) {
    AGENTUI_STATE(36)
  } else if constexpr (PX == 44) {
    AGENTUI_STATE(44)
  } else {
    AGENTUI_STATE(52)
  }
#undef AGENTUI_STATE
}

// The mark of a permission mode at 20 px: plan, accept edits, auto and don't ask (bolt), bypass
// (warning). The default mode has none (null).
const agentglyph::Glyph* modeGlyph(uint8_t permMode);

// The agent's mark: the spark for Claude Code, a bot for any other agent. 28 or 20 px.
template <int PX>
const agentglyph::Glyph& agentGlyph(const uint8_t agent) {
  static_assert(PX == 28 || PX == 20, "agent marks come at 28 and 20 px");
  if constexpr (PX == 28) {
    return agent == AL_AGENT_CLAUDE ? agentglyph::spark28 : agentglyph::bot28;
  } else {
    return agent == AL_AGENT_CLAUDE ? agentglyph::spark20 : agentglyph::bot20;
  }
}

}  // namespace agentui
