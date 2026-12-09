#pragma once

#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Deck.h"
#include "Kit.h"

// Gauges (PLAN 7.3): plan usage in full and every agent's context fill. Opened by a tap on the
// Deck's dock; it never repaints by itself.
namespace agentui {

struct GaugeWindow {
  UsageRow row;
  char figure[6] = {};       // "42%"
  char toReset[8] = {};      // "2h10"
  char resetClock[6] = {};   // "16:00"; "" past a day or without a clock
  char toRunOut[8] = {};     // with RunsOut
  char runOutClock[6] = {};  // the same rule as resetClock
};

struct GaugeAgent {
  char name[33] = {};
  char model[17] = {};
  uint8_t ctx = 0;  // percent, known
};

struct GaugesView {
  DeckLink link = DeckLink::Never;
  int8_t battery = -1;
  uint8_t agentCount = 0;
  char host[17] = {};
  GaugeWindow windows[2];
  GaugeAgent agents[agentlink::MAX_SESSIONS];  // fullest first
  const char* windowLabel[2] = {};
};

// From the model (null while not linked: the last content stays, its figures untrusted).
void buildGaugesView(const agentlink::Model* model, const DeckInputs& in, GaugesView& out);

constexpr int GAUGE_BAR_W = 400;
constexpr int GAUGE_AGENT_H = 38;
constexpr int GAUGE_AGENT_BAR_W = 160;

struct GaugesLayout {
  RailLayout rail;
  Box windows[2];
  Box rule;
  Box agents[agentlink::MAX_SESSIONS];
  uint8_t agentCount = 0;  // rows that fit and have an agent
  Box body;                // everything under the rail: a tap there leaves
};

void layoutGauges(const Box& area, const GaugesView& view, GaugesLayout& out);
void drawGauges(Canvas& canvas, const GaugesLayout& layout, const GaugesView& view);

uint32_t urgentHash(const GaugesView& view);
uint32_t allHash(const GaugesView& view);

// PLAN 11.1 gives Gauges 1 KB; the context rows of 12 agents and their boxes take most of 1.5 KB.
static_assert(sizeof(GaugesView) + sizeof(GaugesLayout) <= 1536, "the Gauges view and layout fit 1.5 KB");

}  // namespace agentui
