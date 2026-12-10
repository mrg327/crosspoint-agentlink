#pragma once

#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Deck.h"
#include "Parts.h"

// Gauges (docs/agentlink/overhaul/REFINE.md 6.4): the one place for figures. Plan usage in full and
// every agent's context fill, fullest first. Opened by a tap on the Deck's usage cell; it never
// repaints by itself. Zones, y from the top of the screen area:
//
//   head      0 to  56  back, the gauges glyph, the battery
//   5h       64 to 120  the label, one gauge with its figure; under it the time to the reset as a tag
//   week    136 to 192  the same (the warning glyph and the time left when it will run out)
//   rule    208
//   agents  216 on      one row of 56 px an agent: its name, a gauge, the figure
//
// Link lost: the lost band; the last values stay. Unknown: an empty track and no figure.
namespace agentui {

struct GaugeWindow {
  UsageRow row;
  char figure[6] = {};  // "42%"
  char tag[8] = {};     // the time to the reset ("2h10"), or to running out (RunsOut)
};

struct GaugeAgent {
  char name[33] = {};
  uint8_t ctx = 0;  // percent, known
};

struct GaugesView {
  DeckLink link = DeckLink::Never;
  int8_t battery = -1;
  uint8_t agentCount = 0;
  GaugeWindow windows[2];
  GaugeAgent agents[agentlink::MAX_SESSIONS];  // fullest first
  const char* windowLabel[2] = {};
};

// From the model (null while not linked: the last content stays, marked Lost).
void buildGaugesView(const agentlink::Model* model, const DeckInputs& in, GaugesView& out);

// The zones' tops, from the area's top.
constexpr int GAUGES_WINDOW_Y[2] = {64, 136};
constexpr int GAUGES_RULE_Y = 208;
constexpr int GAUGES_AGENTS_Y = 216;
constexpr int GAUGES_NAME_W = v2::INDENT_COVER - v2::GAP_ZONE;  // an agent's name; its gauge at INDENT_COVER

struct GaugesLayout {
  v2::HeadLayout head;  // back, the gauges glyph; the battery
  Box band;             // the lost band
  Box labels[2];        // "5h", "wk"
  v2::GaugeLayout gauges[2];
  Box tags[2];  // under each gauge, at INDENT_GLYPH
  Box rule;
  Box agents[agentlink::MAX_SESSIONS];
  uint8_t agentCount = 0;  // rows that fit and have an agent
};

void layoutGauges(const Box& area, const GaugesView& view, GaugesLayout& out);
// An agent's row: its name's box and its gauge.
void layoutGaugesAgent(const Box& row, Box& name, v2::GaugeLayout& gauge);
void drawGauges(Canvas& canvas, const GaugesLayout& layout, const GaugesView& view);

uint32_t urgentHash(const GaugesView& view);
uint32_t allHash(const GaugesView& view);

// PLAN 11.1 gives Gauges 1 KB; the context rows of 12 agents and their boxes take most of 1.5 KB.
static_assert(sizeof(GaugesView) + sizeof(GaugesLayout) <= 1536, "the Gauges view and layout fit 1.5 KB");

}  // namespace agentui
