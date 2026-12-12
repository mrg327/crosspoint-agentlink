#pragma once

#include <AgentUi/Review.h>

#include <memory>
#include <string>
#include <vector>

#include "RecordCanvas.h"

// Review's scenes (PLAN 12 S5), shared by the tests and agentui_preview.
namespace scenes {

// A diff of about 30 lines with two hunks and a run left out, as the daemon sends it.
extern const char* const REVIEW_DIFF;
// A plan (rv 2), a long shell command and an agent's last message.
extern const char* const REVIEW_PLAN;
extern const char* const REVIEW_COMMAND;
extern const char* const REVIEW_MESSAGE;

struct ReviewScene {
  std::string name;
  agentui::ReviewView view;
  std::unique_ptr<agentui::ReviewText> body = std::make_unique<agentui::ReviewText>();
  int page = 0;  // -1: the last
};

std::vector<std::string> reviewSceneNames();
std::unique_ptr<ReviewScene> makeReviewScene(const std::string& name);
// Lays the scene out in X4PRO_AREA, indexes its text with `canvas`'s metrics, pages and draws it.
void drawReviewScene(ReviewScene& scene, RecordCanvas& canvas, agentui::ReviewLayout* layout = nullptr);

}  // namespace scenes
