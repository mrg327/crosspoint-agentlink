#pragma once

#include <AgentUi/Home.h>

#include <memory>
#include <string>
#include <vector>

#include "DeckScenes.h"
#include "RecordCanvas.h"

// Home's scenes (docs/agentlink/overhaul/HOME.md), shared by the tests and agentui_preview. The
// agents come from the Deck's scenes.
namespace scenes {

struct HomeScene {
  std::string name;
  std::unique_ptr<DeckScene> deck;  // the model, usage and link inputs
  agentui::HomeShelf shelf;
  agentui::HomeInputs in;
  bool lost = false;  // built live, then again with the link down
};

std::vector<std::string> homeSceneNames();
std::unique_ptr<HomeScene> makeHomeScene(const std::string& name);
// The view and layout of a scene, drawn into `canvas` in X4PRO_AREA. A scene with a cover gets a
// drawn stand-in where the reader paints the book's own bitmap.
void drawHomeScene(const HomeScene& scene, RecordCanvas& canvas, agentui::HomeView* view = nullptr,
                   agentui::HomeLayout* layout = nullptr);

}  // namespace scenes
