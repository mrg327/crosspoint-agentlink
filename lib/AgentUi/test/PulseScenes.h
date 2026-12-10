#pragma once

#include <AgentLink/Model.h>
#include <AgentUi/Pulse.h>

#include <memory>
#include <string>
#include <vector>

#include "RecordCanvas.h"

// Pulse's scenes (PLAN 12 S8, REFINE.md 6.9): a book page with the pips or the running head, shared
// by the tests and agentui_preview.
namespace scenes {

struct PulseScene {
  std::string name;
  agentlink::Model model;
  agentui::PulseInputs in;
  agentui::PulseMemory memory;
};

// The reader's smallest page margin (CrossPointSettings::SCREEN_MARGIN_MIN): the book's first line
// starts this far below the band.
constexpr int BOOK_MARGIN_MIN = 5;

std::vector<std::string> pulseSceneNames();
std::unique_ptr<PulseScene> makePulseScene(const std::string& name);
// The band the reader keeps above the text for the scene (EpubReaderActivity via agentbanner::band()).
int bookBand(const PulseScene& scene);
// The book's lines: from BOOK_MARGIN_MIN under the band to the area's foot.
agentui::Box bookText(const PulseScene& scene);
// A book page in X4PRO_AREA (the reader's render), then Pulse over it in the same pass. `view` (may be
// null) receives what was built.
void drawPulseScene(PulseScene& scene, RecordCanvas& canvas, agentui::PulseView* view = nullptr);

}  // namespace scenes
