#include "Scenes.h"

#include <AgentUi/Format.h>
#include <AgentUi/Kinds.h>
#include <AgentUi/Kit.h>
#include <AgentUi/Tokens.h>

#include "ColophonScenes.h"
#include "DeckScenes.h"
#include "FocusScenes.h"
#include "HomeScenes.h"
#include "PulseScenes.h"
#include "ReviewScenes.h"

using agentui::Box;
using agentui::ButtonStyle;
using agentui::CardStyle;
namespace ag = agentglyph;

namespace scenes {

const char* const LEGEND_EN[agentui::LEGEND_WORDS] = {
    "Needs you",    "Asks",          "Working", "Done",         "Failed",
    "Idle",         "Run",           "Edit",    "Read",         "Search",
    "Web",          "Sub-agent",     "Plan",    "Git",          "Tests",
    "MCP",          "Other",         "Allow",   "Deny",         "Always",
    "Open on PC",   "Review",        "Type",    "Send",         "Stop",
    "Notify",       "Notify on",     "Snooze",  "Run again",    "Queued",
    "Library",      "File Transfer", "Back",    "USB",          "Bluetooth",
    "PC lost",      "Desk",          "Legend",  "Claude Code",  "Other agent",
    "Pull request", "Files",         "Clock",   "Time left",    "Warning",
    "Project",      "Message",       "Diff",    "Accept edits", "Auto",
    "Trail",        "Settings",      "Plugins", "Expired",      "Hold to confirm",
    "5-hour use",   "Week's use",    "Pace",
};

namespace {

struct Parts {
  RecordCanvas& canvas;
  std::vector<KitPart>* out;
  size_t from = 0;
  void begin() { from = canvas.mark(); }
  void end(const char* name, const Box& box) {
    if (out) out->push_back(KitPart{name, box, from, canvas.mark()});
  }
};

}  // namespace

void drawKit(RecordCanvas& canvas, const Box& area, std::vector<KitPart>* parts) {
  Parts p{canvas, parts};
  Box rest = area;

  // Rail: a title, three marks, the battery.
  agentui::RailLayout rail;
  agentui::layoutRail(rest, 3, rail);
  agentui::RailView rv;
  rv.title = "crosspoint-agentlink-reader";
  rv.marks[0] = &ag::plug28;
  rv.marks[1] = &ag::pin_on28;
  rv.marks[2] = &ag::legend28;
  rv.markCount = 3;
  rv.battery = 3;
  p.begin();
  agentui::drawRail(canvas, rail, rv);
  p.end("rail", rail.rail);
  rest.cutTop(agentui::RAIL_H + agentui::GAP);

  // Batteries, empty to full, and the tabs.
  {
    Box row = rest.cutTop(56);
    for (int q = 0; q <= 4; ++q) {
      const Box slot = row.cutLeft(agentui::BATTERY_SLOT_W);
      p.begin();
      agentui::drawBattery(canvas, slot, q);
      p.end("battery", slot);
    }
    row.cutLeft(agentui::GAP);
    const ag::Glyph* tabs[] = {&ag::wait28, &ag::work28, &ag::trail28};
    p.begin();
    agentui::drawTabs(canvas, row, tabs, 3, 1);
    p.end("tabs", row);
    rest.cutTop(agentui::GAP);
  }

  // Cards.
  {
    Box row = rest.cutTop(64);
    const int w = (row.w - 2 * agentui::GAP) / 3;
    const CardStyle styles[] = {CardStyle::Plain, CardStyle::Hero, CardStyle::NeedsYou};
    for (int i = 0; i < 3; ++i) {
      const Box card = row.cutLeft(w);
      row.cutLeft(agentui::GAP);
      p.begin();
      agentui::drawCard(canvas, card, styles[i]);
      p.end("card", card);
    }
    rest.cutTop(agentui::GAP);
  }

  // Buttons: the four styles at rest, then armed.
  const ButtonStyle styles[] = {ButtonStyle::Primary, ButtonStyle::Outline, ButtonStyle::Quiet, ButtonStyle::Off};
  const ag::Glyph* glyphs[] = {&ag::check44, &ag::cross44, &ag::monitor36, &ag::eye36};
  for (int armed = 0; armed < 2; ++armed) {
    Box row = rest.cutTop(agentui::BTN_SECOND_H);
    const int w = (row.w - 3 * agentui::GAP) / 4;
    for (int i = 0; i < 4; ++i) {
      const Box b = row.cutLeft(w);
      row.cutLeft(agentui::GAP);
      p.begin();
      agentui::drawButton(canvas, b, styles[i], glyphs[i], armed == 1);
      p.end("button", b);
    }
    rest.cutTop(agentui::GAP);
  }
  // A primary button with a figure, and a quiet one.
  {
    Box row = rest.cutTop(agentui::BTN_QUIET_H);
    const int w = (row.w - agentui::GAP) / 2;
    const Box a = row.cutLeft(w);
    row.cutLeft(agentui::GAP);
    p.begin();
    agentui::drawButton(canvas, a, ButtonStyle::Primary, &ag::send36, false, "Send");
    p.end("button", a);
    p.begin();
    agentui::drawButton(canvas, row, ButtonStyle::Quiet, &ag::keyboard36, false, "1/3");
    p.end("button", row);
    rest.cutTop(agentui::GAP);
  }

  // Bars: unknown; a fill; a fill with its pace; a fill, a pace and a projected tail.
  {
    const agentui::BarSpec bars[] = {{-1, -1, -1}, {400, -1, -1}, {620, 500, -1}, {300, 450, 720}};
    for (const auto& bar : bars) {
      const Box b = rest.cutTop(agentui::BAR_BOX_H);
      p.begin();
      agentui::drawBar(canvas, b, bar);
      p.end("bar", b);
      rest.cutTop(agentui::GAP);
    }
  }

  // Chips with figures from Format, and pills.
  {
    Box row = rest.cutTop(32);
    char fig[4][12];
    agentui::formatCount(fig[0], sizeof(fig[0]), 1234);
    agentui::formatDuration(fig[1], sizeof(fig[1]), 3900);
    agentui::formatClock(fig[2], sizeof(fig[2]), 1765291500, 60);
    agentui::formatTimeLeft(fig[3], sizeof(fig[3]), 7800);
    const ag::Glyph* chipGlyphs[] = {&ag::diff20, &ag::hourglass20, &ag::clock20, &ag::rerun20};
    for (int i = 0; i < 4; ++i) {
      const int w = agentui::chipWidth(canvas, chipGlyphs[i], fig[i]);
      const Box b = row.cutLeft(w);
      p.begin();
      agentui::drawChip(canvas, b, chipGlyphs[i], fig[i]);
      p.end("chip", b);
      row.cutLeft(16);
    }
    rest.cutTop(agentui::GAP);
  }
  {
    Box row = rest.cutTop(40);
    const char* pills[] = {"1/3", "12", "+4"};
    for (const char* t : pills) {
      const Box b = row.cutLeft(72);
      row.cutLeft(agentui::GAP);
      p.begin();
      agentui::drawPill(canvas, b, t);
      p.end("pill", b);
    }
    // Pips: needs you, working, finished, failed.
    const agentui::Pip pips[] = {agentui::Pip::NeedsYou, agentui::Pip::Working, agentui::Pip::Finished,
                                 agentui::Pip::Failed};
    const Box pb = row.cutRight(agentui::pipsWidth(4));
    p.begin();
    agentui::drawPips(canvas, pb, pips, 4);
    p.end("pips", pb);
    rest.cutTop(agentui::GAP);
  }

  // Page dots: 3 pages, 7 pages, and 9 (a figure).
  {
    Box row = rest.cutTop(32);
    const int w = row.w / 3;
    const int dots[][2] = {{0, 3}, {3, 7}, {2, 9}};
    for (const auto& d : dots) {
      const Box b = row.cutLeft(w);
      p.begin();
      agentui::drawPageDots(canvas, b, d[0], d[1]);
      p.end("dots", b);
    }
    rest.cutTop(agentui::GAP);
  }

  // The ribbon: calls oldest first, sub-agent calls raised, a failed one, the newest running.
  {
    const Box b = rest.cutTop(agentui::RIBBON_H);
    const agentui::RibbonCall calls[] = {
        {agentui::KIND_READ, false, false, false},  {agentui::KIND_SEARCH, false, false, false},
        {agentui::KIND_AGENT, false, false, false}, {agentui::KIND_READ, true, false, false},
        {agentui::KIND_WEB, true, false, false},    {agentui::KIND_EDIT, false, false, false},
        {agentui::KIND_TEST, false, true, false},   {agentui::KIND_EDIT, false, false, false},
        {agentui::KIND_GIT, false, false, false},   {agentui::KIND_MCP, false, false, false},
        {agentui::KIND_PLAN, false, false, false},  {agentui::KIND_SHELL, false, false, true},
    };
    p.begin();
    agentui::drawRibbon(canvas, b, calls, static_cast<int>(sizeof(calls) / sizeof(calls[0])));
    p.end("ribbon", b);
    rest.cutTop(agentui::GAP);
  }

  // Hatch: a card no longer live, a glyph on a clear patch.
  {
    const Box b = rest.cutTop(56);
    p.begin();
    agentui::drawCard(canvas, b, CardStyle::Plain);
    agentui::drawHatch(canvas, b.inset(4));
    const Box patch = b.centred(44, 44);
    agentui::clearPatch(canvas, patch);
    canvas.glyph(ag::monitor_off36, patch.x + 4, patch.y + 4, true);
    p.end("hatch", b);
  }
}

void drawLegendPage(RecordCanvas& canvas, const Box& area, const int page) {
  agentui::LegendLayout layout;
  agentui::layoutLegend(area, page, layout);
  agentui::LegendView view;
  view.page = layout.page;
  view.battery = 3;
  for (size_t i = 0; i < agentui::LEGEND_WORDS; ++i) view.words[i] = LEGEND_EN[i];
  view.windowLabel[0] = "5h";
  view.windowLabel[1] = "wk";
  // The settings as they come: marks on, the glow for requests.
  view.settings[0] = 1;
  view.settings[1] = 1;
  view.settingWords[0] = "Marks";
  view.settingWords[1] = "Glow";
  view.settings[2] = 2;
  view.settingWords[2] = "Blot";
  view.settings[3] = 1;
  view.settingWords[3] = "Home";
  agentui::drawLegend(canvas, layout, view);
}

std::vector<Scene> all() {
  std::vector<Scene> out{{"kit", -1}};
  for (const std::string& name : pulseSceneNames()) out.push_back({name, -1, false, false, false, true});
  for (const std::string& name : colophonSceneNames()) out.push_back({name, -1, false, false, false, false, true});
  const int pages = agentui::legendPages(X4PRO_AREA);
  for (int i = 0; i < pages; ++i) out.push_back({"legend-" + std::to_string(i + 1), i});
  for (const std::string& name : homeSceneNames()) {
    Scene scene{name, -1};
    scene.home = true;
    out.push_back(scene);
  }
  for (const std::string& name : deckSceneNames()) out.push_back({name, -1, true});
  for (const std::string& name : reviewSceneNames()) out.push_back({name, -1, false, true});
  for (const std::string& name : focusSceneNames()) out.push_back({name, -1, false, false, true});
  return out;
}

void draw(const Scene& scene, RecordCanvas& canvas) {
  if (scene.home) {
    if (const auto sc = makeHomeScene(scene.name)) drawHomeScene(*sc, canvas);
  } else if (scene.colophon) {
    if (const auto sc = makeColophonScene(scene.name)) drawColophonScene(*sc, canvas);
  } else if (scene.pulse) {
    if (const auto sc = makePulseScene(scene.name)) drawPulseScene(*sc, canvas);
  } else if (scene.focus) {
    if (const auto sc = makeFocusScene(scene.name)) drawFocusScene(*sc, canvas);
  } else if (scene.review) {
    if (const auto sc = makeReviewScene(scene.name)) drawReviewScene(*sc, canvas);
  } else if (scene.deck) {
    const auto sc = makeDeckScene(scene.name);
    if (!sc) return;
    if (scene.name.rfind("gauges", 0) == 0) {
      drawGaugesScene(*sc, canvas);
    } else {
      drawDeckScene(*sc, canvas);
    }
  } else if (scene.legendPage < 0) {
    drawKit(canvas, X4PRO_AREA);
  } else {
    drawLegendPage(canvas, X4PRO_AREA, scene.legendPage);
  }
}

}  // namespace scenes
