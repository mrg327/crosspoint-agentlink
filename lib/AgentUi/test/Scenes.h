#pragma once

#include <AgentUi/Box.h>
#include <AgentUi/Legend.h>

#include <cstddef>
#include <string>
#include <vector>

#include "RecordCanvas.h"

// Named scenes, shared by the tests and agentui_preview (PLAN 9.3).
namespace scenes {

// The X4 Pro's screen area clear of the bezel (agentscreens::screenArea on the reader).
constexpr agentui::Box X4PRO_AREA{7, 9, 466, 788};
constexpr int SCREEN_W = 480;
constexpr int SCREEN_H = 800;

// The Legend's English words, as lib/I18n/translations/english.yaml has them.
extern const char* const LEGEND_EN[agentui::LEGEND_WORDS];
extern const char* const LEGEND_GROUPS_EN[agentui::LEGEND_GROUPS];

// One component the kit scene drew: its box and the calls it made.
struct KitPart {
  std::string name;
  agentui::Box box;
  size_t from;
  size_t to;
};

// Every Kit component in every state.
void drawKit(RecordCanvas& canvas, const agentui::Box& area, std::vector<KitPart>* parts = nullptr);
// Kit II (REFINE.md 3.6): every part once, each in its states, on a canvas taller than the panel.
constexpr int KIT2_H = 1600;
constexpr agentui::Box KIT2_AREA{7, 9, 466, KIT2_H - 18};
void drawKit2(RecordCanvas& canvas, const agentui::Box& area, std::vector<KitPart>* parts = nullptr);
// The Legend's page `page`.
void drawLegendPage(RecordCanvas& canvas, const agentui::Box& area, int page);

struct Scene {
  std::string name;
  int legendPage;         // -1 for the kit or a Deck / Gauges scene
  bool deck = false;      // a scene of DeckScenes.h
  bool review = false;    // a scene of ReviewScenes.h
  bool focus = false;     // a scene of FocusScenes.h
  bool pulse = false;     // a scene of PulseScenes.h
  bool colophon = false;  // a scene of ColophonScenes.h
  bool home = false;      // a scene of HomeScenes.h
  bool kit2 = false;      // the second pass's parts
  int height = SCREEN_H;  // the canvas's height
};
// The screen area a scene is drawn in.
agentui::Box areaOf(const Scene& scene);
std::vector<Scene> all();
void draw(const Scene& scene, RecordCanvas& canvas);

}  // namespace scenes
