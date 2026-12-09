#pragma once

#include <AgentLink/Link.h>
#include <AgentLink/Model.h>
#include <AgentUi/Focus.h>

#include <memory>
#include <string>
#include <vector>

#include "RecordCanvas.h"

// Focus's scenes (PLAN 12 S6), shared by the tests and agentui_preview. The acts are listed as
// AgentDetailActivity::rebuild() lists its buttons for the same request.
namespace scenes {

struct FocusScene {
  std::string name;
  agentlink::Model model;
  std::unique_ptr<agentlink::Detail> detail = std::make_unique<agentlink::Detail>();
  agentui::FocusView view;
};

std::vector<std::string> focusSceneNames();
std::unique_ptr<FocusScene> makeFocusScene(const std::string& name);
// Lays the scene out in X4PRO_AREA, indexes its content box with `canvas`'s metrics and draws it.
void drawFocusScene(FocusScene& scene, RecordCanvas& canvas, agentui::FocusLayout* layout = nullptr);

// Adds act `act` to `v` (label and indexes for an option row).
void addAct(agentui::FocusView& v, agentui::FocusAct act, const char* label = "", uint8_t a = 0, uint8_t b = 0,
            bool picked = false);

}  // namespace scenes
