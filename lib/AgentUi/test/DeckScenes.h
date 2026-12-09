#pragma once

#include <AgentLink/Link.h>
#include <AgentLink/Model.h>
#include <AgentUi/Deck.h>
#include <AgentUi/Gauges.h>

#include <memory>
#include <string>
#include <vector>

#include "RecordCanvas.h"

// The Deck's and Gauges' scenes (PLAN 12 S4), shared by the tests and agentui_preview.
namespace scenes {

constexpr uint32_t NOW = 1765291500;  // the scenes' clock (unix)
constexpr uint32_t NOW_MS = 500000;   // the device clock at NOW

struct DeckScene {
  std::string name;
  agentlink::Model model;
  agentlink::Usage usage;
  agentlink::Graph graph;
  agentui::DeckInputs in;
  bool lost = false;  // built live, then again with the link down
};

// A session added to `m` (created when absent).
agentlink::Session& addSession(agentlink::Model& m, uint32_t sid, const char* repo, uint8_t state, uint32_t ageS,
                               uint8_t agent = AL_AGENT_CLAUDE);
// A request for `sid`.
agentlink::Attention& addRequest(agentlink::Model& m, uint32_t rid, uint32_t sid, uint8_t kind);
// Usage read a minute ago: 5h at 42% resetting in 2h10, week at 18% resetting in 3d5h.
agentlink::Usage freshUsage();

// The scene names, in the order of a first look.
std::vector<std::string> deckSceneNames();
// Builds the named scene; null for a name it does not know.
std::unique_ptr<DeckScene> makeDeckScene(const std::string& name);
// The view and layout of a scene, drawn into `canvas` in X4PRO_AREA.
void drawDeckScene(const DeckScene& scene, RecordCanvas& canvas, agentui::DeckView* view = nullptr,
                   agentui::DeckLayout* layout = nullptr);
// The same for Gauges ("gauges" and "gauges-unknown").
void drawGaugesScene(const DeckScene& scene, RecordCanvas& canvas, agentui::GaugesView* view = nullptr,
                     agentui::GaugesLayout* layout = nullptr);

}  // namespace scenes
