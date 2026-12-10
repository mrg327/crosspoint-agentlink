#include "Scenes.h"

#include <AgentUi/Format.h>
#include <AgentUi/Kinds.h>
#include <AgentUi/Kit.h>
#include <AgentUi/Parts.h>
#include <AgentUi/Tokens.h>

#include <cstring>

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
    "Needs you: a request waits",
    "Working on a turn",
    "Done: the turn finished",
    "Failed: the turn hit an error",
    "Idle: no turn running",
    "A shell command",
    "An edit to a file",
    "Reading a file",
    "A search of the code",
    "A page from the web",
    "A sub-agent at work",
    "A question for you",
    "A plan to approve",
    "Git, or the branch",
    "Running the tests",
    "A tool server (MCP)",
    "Any other call",
    "Allow: hold until it fills",
    "Deny, or none picked",
    "Always allow: a standing rule",
    "More: the other answers",
    "Open or answer on the PC",
    "Read it all",
    "Type a reply",
    "Send the answers",
    "Stop the turn: hold",
    "Notify when done",
    "Will notify when done",
    "Snooze 30 min",
    "Run the job again",
    "Queued for the next turn",
    "Back",
    "Usage of the plan's windows",
    "This legend",
    "Desk mode: the list stays up",
    "Library",
    "File Transfer",
    "Settings",
    "Plugins",
    "The book you read",
    "Linked by USB",
    "Linked by Bluetooth",
    "Bluetooth is off",
    "The PC is not there",
    "Answered on the PC",
    "Claude Code",
    "Another agent",
    "The project's folder",
    "A pull request",
    "Files changed",
    "Lines added and removed",
    "Time the turn took",
    "Time left to answer",
    "Not accepted, and why",
    "The agent's last message",
    "Edits made without asking",
    "Auto mode: it asks nothing",
    "Details: the turn's calls",
    "Glow: the frontlight wakes",
    "Blot: the agents' mood",
    "A mark an agent, over a book",
    "More to read: tap the text",
    "Hold: the mark fills in 1 s",
    "Hold longer: 1.5 s",
    "Expired: answer on the PC",
    "The link to the PC is lost",
    "Used, and where it heads",
    "Where an even pace would be",
};

const char* const LEGEND_GROUPS_EN[agentui::LEGEND_GROUPS] = {
    "States", "Kinds of call", "Acts", "Marks", "Drawn", "Settings",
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

void drawKit2(RecordCanvas& canvas, const Box& area, std::vector<KitPart>* parts) {
  namespace v2 = agentui::v2;
  Parts p{canvas, parts};
  const Box col = v2::column(area);
  int y = area.y;
  // A strip of the area `h` high at y, and the next zone GAP_ZONE under it.
  const auto take = [&area, &y](const int h) {
    const Box b{area.x, y, area.w, h};
    y += h + v2::GAP_ZONE;
    return b;
  };

  // The head, as Focus has it: back, the agent, a timer, page dots, the battery; the lost band under it.
  {
    const Box zone = take(v2::HEAD_H + v2::UNIT);
    v2::HeadSpec spec;
    spec.timer = true;
    spec.pages = 3;
    v2::HeadLayout head;
    v2::layoutHead(zone, spec, head);
    v2::HeadView view;
    view.back = &ag::back24;
    view.glyph = &ag::run24;
    view.name = "infra";
    view.timerGlyph = &ag::hourglass24;
    view.timer = "1m";
    view.page = 0;
    view.pages = 3;
    view.battery = 3;
    p.begin();
    v2::drawHead(canvas, head, view);
    p.end("head", head.head);
    const Box band = v2::lostBand(head);
    p.begin();
    v2::drawLostBand(canvas, band);
    p.end("lost", band);
  }

  // The slim head, a book's running head: state, name, title, the other agents as pips.
  {
    const Box zone = take(v2::HEAD_SLIM_H);
    v2::HeadSpec spec;
    spec.slim = true;
    spec.pips = true;
    v2::HeadLayout head;
    v2::layoutHead(zone, spec, head);
    const ag::Glyph* pips[] = {&ag::work16, &ag::done16, &ag::done16};
    v2::HeadView view;
    view.glyph = &ag::wait24;
    view.name = "webapp";
    view.title = "Run shell command";
    view.pips = pips;
    view.pipCount = 3;
    p.begin();
    v2::drawHead(canvas, head, view);
    p.end("slim", head.head);
  }

  // The head, as Home has it: the link, one mark, the battery; then a rule.
  {
    const Box zone = take(v2::HEAD_H);
    v2::HeadSpec spec;
    spec.back = false;
    spec.marks = 1;
    v2::HeadLayout head;
    v2::layoutHead(zone, spec, head);
    v2::HeadView view;
    view.glyph = &ag::bt24;
    view.marks[0] = &ag::legend24;
    view.battery = 4;
    p.begin();
    v2::drawHead(canvas, head, view);
    p.end("head", head.head);
    const Box rule = v2::ruleAt(area, take(v2::W_LINE).y);
    p.begin();
    v2::drawRule(canvas, rule);
    p.end("rule", rule);
  }

  // Rows: two lines with a tag, chosen; one line.
  {
    const Box zone = take(v2::ROW_H + v2::ROW1_H);
    v2::RowLayout row;
    v2::layoutRow(Box{col.x, zone.y, col.w, zone.h}, v2::ROW_H, true, row);
    v2::RowView view;
    view.glyph = &ag::work32;
    view.name = "infra";
    view.line = "Build the release";
    view.tagGlyph = &ag::hourglass24;
    view.tag = "12m";
    view.chosen = true;
    p.begin();
    v2::drawRow(canvas, row, view);
    p.end("row", row.row);
    v2::layoutRow(Box{col.x, zone.y + v2::ROW_H, col.w, v2::ROW1_H}, v2::ROW1_H, false, row);
    v2::RowView one;
    one.glyph = &ag::done32;
    one.name = "webapp";
    p.begin();
    v2::drawRow(canvas, row, one);
    p.end("row", row.row);
  }

  // Option rows: plain, and picked with a second line.
  {
    const Box zone = take(v2::ROW1_H + v2::GAP + v2::ROW_H);
    const Box plain{col.x, zone.y, col.w, v2::ROW1_H};
    v2::OptionView a;
    a.text = "Postgres";
    p.begin();
    v2::drawOption(canvas, plain, a);
    p.end("option", plain);
    const Box picked{col.x, plain.bottom() + v2::GAP, col.w, v2::ROW_H};
    v2::OptionView b;
    b.text = "SQLite";
    b.line = "One file, no server";
    b.picked = true;
    b.check = &ag::check24;
    p.begin();
    v2::drawOption(canvas, picked, b);
    p.end("option", picked);
  }

  // Cells: plain, held, chosen; with a word, with the hold mark.
  {
    const Box zone = take(2 * v2::CELL_H + v2::GAP);
    const int w = 136;
    const v2::CellView states[3] = {
        {&ag::cross48, nullptr, nullptr, false, false},
        {&ag::check48, nullptr, nullptr, true, false},
        {&ag::keyboard32, nullptr, nullptr, false, true},
    };
    for (int i = 0; i < 3; ++i) {
      const Box cell{col.x + i * (w + v2::GAP), zone.y, w, v2::CELL_H};
      p.begin();
      v2::drawCell(canvas, cell, states[i]);
      p.end("cell", cell);
    }
    const int y2 = zone.y + v2::CELL_H + v2::GAP;
    const Box word{col.x, y2, 216, v2::CELL_H};
    p.begin();
    v2::drawCell(canvas, word, v2::CellView{&ag::keyboard32, "Type", nullptr, false, false});
    p.end("cell", word);
    const Box held{word.right() + v2::GAP, y2, col.right() - word.right() - v2::GAP, v2::CELL_H};
    p.begin();
    v2::drawCell(canvas, held, v2::CellView{&ag::check48, nullptr, &ag::hold24, false, false});
    p.end("cell", held);
  }

  // The gauge: a fill, the pace tick, the projected tail, the figure.
  {
    const Box zone = take(v2::GAUGE_H);
    v2::GaugeLayout gauge;
    v2::layoutGauge(Box{col.x, zone.y, col.w, zone.h}, gauge);
    v2::GaugeView view;
    view.fill = 420;
    view.pace = 500;
    view.tail = 700;
    view.figure = "42%";
    p.begin();
    v2::drawGauge(canvas, gauge, view);
    p.end("gauge", gauge.gauge);
  }

  // Pips (eight agents: six and "+2"), page dots for three pages and for nine.
  {
    const Box zone = take(v2::FOOT_H);
    const ag::Glyph* pips[] = {&ag::wait16,  &ag::work16, &ag::work16, &ag::done16,
                               &ag::error16, &ag::done16, &ag::work16, &ag::done16};
    const Box pb{col.x, zone.y, 208, zone.h};
    p.begin();
    v2::drawPips(canvas, pb, pips, 8);
    p.end("pips", pb);
    const Box nine{col.right() - v2::dotsSlotWidth(9), zone.y, v2::dotsSlotWidth(9), zone.h};
    p.begin();
    v2::drawPageDots(canvas, nine, 2, 9);
    p.end("dots", nine);
    const Box three{nine.x - v2::GAP_ZONE - v2::dotsSlotWidth(3), zone.y, v2::dotsSlotWidth(3), zone.h};
    p.begin();
    v2::drawPageDots(canvas, three, 1, 3);
    p.end("dots", three);
  }

  // Content that goes on: three lines of a command, the dog-ear at its bottom right.
  {
    const Box zone = take(3 * v2::PITCH_FINE + v2::UNIT);
    const Box text{col.x, zone.y, col.w, zone.h};
    const char* lines[] = {"cargo build --release --locked --target", " x86_64-unknown-linux-gnu &&",
                           " RUST_LOG=agentlink=debug ./target/"};
    p.begin();
    for (int i = 0; i < 3; ++i) {
      canvas.text(agentui::Font::Fine, text.x, text.y + i * v2::PITCH_FINE, lines[i], strlen(lines[i]), true);
    }
    p.end("text", text);
    const Box ear = v2::dogEar(text);
    p.begin();
    v2::drawDogEar(canvas, ear);
    p.end("dogear", ear);
  }

  // The pet at home: the agents zone of Home, with the name, the title and the other agents.
  {
    const Box zone = take(v2::LEAD_H + v2::GAP_ZONE);
    const Box pet = v2::petBox(Box{col.x, zone.y + v2::UNIT, col.w, zone.h});
    p.begin();
    v2::drawPet(canvas, pet, agentui::Mood::Alert, 2, false);
    p.end("pet", pet);
    const int x = col.x + v2::INDENT_PET;
    p.begin();
    canvas.text(agentui::Font::ReadBold, x, zone.y + v2::UNIT, "webapp", 6, true);
    canvas.text(agentui::Font::Read, x, zone.y + v2::UNIT + v2::PITCH_READ, "Run shell command", 17, true);
    const ag::Glyph* others[] = {&ag::work16, &ag::work16, &ag::done16};
    v2::drawPips(canvas, Box{x, zone.y + 128, col.right() - x, v2::PIP}, others, 3);
    p.end("agents", Box{col.x, zone.y, col.w, zone.h});
  }

  // The dock: four glyphs, the first chosen.
  {
    const Box zone = take(v2::DOCK_H);
    v2::DockLayout dock;
    v2::layoutDock(zone, 4, dock);
    const ag::Glyph* glyphs[] = {&ag::library32, &ag::folder32, &ag::transfer32, &ag::gear32};
    p.begin();
    v2::drawDock(canvas, dock, glyphs, 0);
    p.end("dock", dock.dock);
  }

  // The notice line and the bar: Deny, More, Allow held for 1 s.
  {
    const Box zone = take(v2::FOOT_H + v2::GAP + v2::CELL_H);
    const Box notice = v2::noticeLine(zone);
    p.begin();
    v2::drawNotice(canvas, notice, &ag::hold24, "Hold to confirm");
    p.end("notice", notice);
    v2::BarLayout bar;
    v2::layoutBar(zone, bar);
    v2::BarView view;
    view.cells[0] = v2::CellView{&ag::cross48, nullptr, nullptr, false, false};
    view.cells[1] = v2::CellView{&ag::more32, nullptr, nullptr, false, false};
    view.cells[2] = v2::CellView{&ag::check48, nullptr, &ag::hold24, false, false};
    view.present[0] = view.present[1] = view.present[2] = true;
    p.begin();
    v2::drawBar(canvas, bar, view);
    p.end("bar", bar.bar);
  }

  // The sheet with three rows: Always allow with its rule whole (chosen, held 1.5 s), Answer on the
  // PC, Read it all.
  {
    const bool tall[] = {true, false, false};
    const int h = 2 * v2::UNIT + v2::SHEET_TALL_H + 2 * v2::ROW_H;
    const Box zone = take(h);
    v2::SheetLayout sheet;
    v2::layoutSheet(zone, 3, tall, sheet);
    v2::SheetRow rows[3];
    rows[0].glyph = &ag::always32;
    rows[0].text = "Always allow";
    rows[0].lines[0] = "Bash(cargo build:*)";
    rows[0].lines[1] = "this project, this command";
    rows[0].hold = &ag::hold_long24;
    rows[1].glyph = &ag::monitor32;
    rows[1].text = "Answer on the PC";
    rows[2].glyph = &ag::eye32;
    rows[2].text = "Read it all";
    p.begin();
    v2::drawSheet(canvas, sheet, rows, 0);
    p.end("sheet", sheet.sheet);
  }
}

void drawLegendPage(RecordCanvas& canvas, const Box& area, const int page) {
  agentui::LegendLayout layout;
  agentui::layoutLegend(area, page, layout);
  agentui::LegendView view;
  view.battery = 3;
  for (size_t i = 0; i < agentui::LEGEND_WORDS; ++i) view.words[i] = LEGEND_EN[i];
  for (size_t i = 0; i < agentui::LEGEND_GROUPS; ++i) view.groups[i] = LEGEND_GROUPS_EN[i];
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
  {
    Scene kit2{"kit2", -1};
    kit2.kit2 = true;
    kit2.height = KIT2_H;
    out.push_back(kit2);
  }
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

Box areaOf(const Scene& scene) { return scene.kit2 ? KIT2_AREA : X4PRO_AREA; }

void draw(const Scene& scene, RecordCanvas& canvas) {
  if (scene.kit2) {
    drawKit2(canvas, KIT2_AREA);
  } else if (scene.home) {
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
