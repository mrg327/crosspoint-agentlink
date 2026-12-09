#pragma once

#include <AgentLink/Model.h>
#include <AgentUi/Pulse.h>

#include <memory>
#include <string>
#include <vector>

#include "RecordCanvas.h"

// Pulse's scenes (PLAN 12 S8): a book page with the pips or a banner, shared by the tests and
// agentui_preview.
namespace scenes {

struct PulseScene {
  std::string name;
  agentlink::Model model;
  agentui::PulseInputs in;
  agentui::PulseMemory memory;
};

std::vector<std::string> pulseSceneNames();
std::unique_ptr<PulseScene> makePulseScene(const std::string& name);
// A book page in X4PRO_AREA, then Pulse over it. `view` (may be null) receives what was built.
void drawPulseScene(PulseScene& scene, RecordCanvas& canvas, agentui::PulseView* view = nullptr);

}  // namespace scenes
