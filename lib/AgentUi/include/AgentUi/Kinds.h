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

// A call kind's glyph at 32 or 24 px.
template <int PX>
const agentglyph::Glyph& kindGlyph(const uint8_t kind) {
  static_assert(PX == 32 || PX == 24, "call kinds come at 32 and 24 px");
  using namespace agentglyph;
  if constexpr (PX == 32) {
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
  } else {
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
  }
}

// The five states (REFINE.md 4.4), one ink family at every size: a ring (Idle), a ring with its right
// half filled (Work), a ring with a check (Done), a solid disc with a paper bang (Wait: needs you)
// and one with a paper cross (Error). A waiting question is Wait: the kind glyph beside it says it
// is a question.
enum class State : uint8_t { Idle, Work, Done, Wait, Error };

// A session's state as the screens show it: Wait while `waiting` (a request of the session waits),
// else from the daemon's state. Input with nothing waiting (answered, expired, or handed to the PC)
// shows Work: the turn is still live, same as Pulse's pip for an overflowed request.
State sessionState(uint8_t state, bool waiting);

// A state's glyph at 16 (the pips), 24, 32 or 48 px.
template <int PX>
const agentglyph::Glyph& stateGlyph(const State state) {
  static_assert(PX == 16 || PX == 24 || PX == 32 || PX == 48, "states come at 16, 24, 32 and 48 px");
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
  } else {
    AGENTUI_STATE(48)
  }
#undef AGENTUI_STATE
}

// The mark of a permission mode at 24 px: plan, accept edits, auto and don't ask (bolt), bypass
// (warning). The default mode has none (null).
const agentglyph::Glyph* modeGlyph(uint8_t permMode);

}  // namespace agentui
