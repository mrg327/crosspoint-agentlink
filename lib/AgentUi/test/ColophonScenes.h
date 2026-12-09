#pragma once

#include <AgentUi/Colophon.h>

#include <memory>
#include <string>
#include <vector>

#include "RecordCanvas.h"

// The Colophon's scenes (FUN.md): the sleep screen on four kinds of day, shared by the tests and
// agentui_preview. Each ledger is filled through ledgerScan, as the reader fills it.
namespace scenes {

constexpr int COLOPHON_TZ_MIN = 60;

struct ColophonScene {
  std::string name;
  agentui::DayLedger ledger;
  agentui::Mood mood = agentui::Mood::Asleep;
  uint32_t nowUnix = 0;
};

// Unix seconds of `hour`:`minute` local on the scenes' day, `daysAgo` days back.
uint32_t colophonAt(int hour, int minute, int daysAgo = 0);

std::vector<std::string> colophonSceneNames();
std::unique_ptr<ColophonScene> makeColophonScene(const std::string& name);
// The whole screen (the sleep screen has no bezel margin to keep clear of: it uses X4PRO_AREA all the same).
void drawColophonScene(const ColophonScene& scene, RecordCanvas& canvas, agentui::ColophonView* view = nullptr,
                       agentui::ColophonLayout* layout = nullptr);

}  // namespace scenes
