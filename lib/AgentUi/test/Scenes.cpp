#include "Scenes.h"

#include <AgentUi/Format.h>
#include <AgentUi/Kinds.h>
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

void drawKit2(RecordCanvas& canvas, const Box& area, std::vector<KitPart>* parts) {
  Parts p{canvas, parts};
  const Box col = agentui::column(area);
  int y = area.y;
  // A strip of the area `h` high at y, and the next zone GAP_ZONE under it.
  const auto take = [&area, &y](const int h) {
    const Box b{area.x, y, area.w, h};
    y += h + agentui::GAP_ZONE;
    return b;
  };

  // The head, as Focus has it: back, the agent, a timer, page dots, the battery; the lost band under it.
  {
    const Box zone = take(agentui::HEAD_H + agentui::UNIT);
    agentui::HeadSpec spec;
    spec.timer = true;
    spec.pages = 3;
    agentui::HeadLayout head;
    agentui::layoutHead(zone, spec, head);
    agentui::HeadView view;
    view.back = &ag::back24;
    view.glyph = &ag::run24;
    view.name = "infra";
    view.timerGlyph = &ag::hourglass24;
    view.timer = "1m";
    view.page = 0;
    view.pages = 3;
    view.battery = 3;
    p.begin();
    agentui::drawHead(canvas, head, view);
    p.end("head", head.head);
    const Box band = agentui::lostBand(head);
    p.begin();
    agentui::drawLostBand(canvas, band);
    p.end("lost", band);
  }

  // The slim head, a book's running head: state, name, title, the other agents as pips.
  {
    const Box zone = take(agentui::HEAD_SLIM_H);
    agentui::HeadSpec spec;
    spec.slim = true;
    spec.pips = true;
    agentui::HeadLayout head;
    agentui::layoutHead(zone, spec, head);
    const ag::Glyph* pips[] = {&ag::work16, &ag::done16, &ag::done16};
    agentui::HeadView view;
    view.glyph = &ag::wait24;
    view.name = "webapp";
    view.title = "Run shell command";
    view.pips = pips;
    view.pipCount = 3;
    p.begin();
    agentui::drawHead(canvas, head, view);
    p.end("slim", head.head);
  }

  // The head, as Home has it: the link, one mark, the battery; then a rule.
  {
    const Box zone = take(agentui::HEAD_H);
    agentui::HeadSpec spec;
    spec.back = false;
    spec.marks = 1;
    agentui::HeadLayout head;
    agentui::layoutHead(zone, spec, head);
    agentui::HeadView view;
    view.glyph = &ag::bt24;
    view.marks[0] = &ag::legend24;
    view.battery = 4;
    p.begin();
    agentui::drawHead(canvas, head, view);
    p.end("head", head.head);
    const Box rule = agentui::ruleAt(area, take(agentui::W_LINE).y);
    p.begin();
    agentui::drawRule(canvas, rule);
    p.end("rule", rule);
  }

  // Rows: two lines with a tag, chosen; one line.
  {
    const Box zone = take(agentui::ROW_H + agentui::ROW1_H);
    agentui::RowLayout row;
    agentui::layoutRow(Box{col.x, zone.y, col.w, zone.h}, agentui::ROW_H, true, row);
    agentui::RowView view;
    view.glyph = &ag::work32;
    view.name = "infra";
    view.line = "Build the release";
    view.tagGlyph = &ag::hourglass24;
    view.tag = "12m";
    view.chosen = true;
    p.begin();
    agentui::drawRow(canvas, row, view);
    p.end("row", row.row);
    agentui::layoutRow(Box{col.x, zone.y + agentui::ROW_H, col.w, agentui::ROW1_H}, agentui::ROW1_H, false, row);
    agentui::RowView one;
    one.glyph = &ag::done32;
    one.name = "webapp";
    p.begin();
    agentui::drawRow(canvas, row, one);
    p.end("row", row.row);
  }

  // Option rows: plain, and picked with a second line.
  {
    const Box zone = take(agentui::ROW1_H + agentui::GAP + agentui::ROW_H);
    const Box plain{col.x, zone.y, col.w, agentui::ROW1_H};
    agentui::OptionView a;
    a.text = "Postgres";
    p.begin();
    agentui::drawOption(canvas, plain, a);
    p.end("option", plain);
    const Box picked{col.x, plain.bottom() + agentui::GAP, col.w, agentui::ROW_H};
    agentui::OptionView b;
    b.text = "SQLite";
    b.line = "One file, no server";
    b.picked = true;
    b.check = &ag::check24;
    p.begin();
    agentui::drawOption(canvas, picked, b);
    p.end("option", picked);
  }

  // Cells: plain, held, chosen; with a word, with the hold mark.
  {
    const Box zone = take(2 * agentui::CELL_H + agentui::GAP);
    const int w = 136;
    const agentui::CellView states[3] = {
        {&ag::cross48, nullptr, nullptr, false, false},
        {&ag::check48, nullptr, nullptr, true, false},
        {&ag::keyboard32, nullptr, nullptr, false, true},
    };
    for (int i = 0; i < 3; ++i) {
      const Box cell{col.x + i * (w + agentui::GAP), zone.y, w, agentui::CELL_H};
      p.begin();
      agentui::drawCell(canvas, cell, states[i]);
      p.end("cell", cell);
    }
    const int y2 = zone.y + agentui::CELL_H + agentui::GAP;
    const Box word{col.x, y2, 216, agentui::CELL_H};
    p.begin();
    agentui::drawCell(canvas, word, agentui::CellView{&ag::keyboard32, "Type", nullptr, false, false});
    p.end("cell", word);
    const Box held{word.right() + agentui::GAP, y2, col.right() - word.right() - agentui::GAP, agentui::CELL_H};
    p.begin();
    agentui::drawCell(canvas, held, agentui::CellView{&ag::check48, nullptr, &ag::hold24, false, false});
    p.end("cell", held);
  }

  // The gauge: a fill, the pace tick, the projected tail, the figure.
  {
    const Box zone = take(agentui::GAUGE_H);
    agentui::GaugeLayout gauge;
    agentui::layoutGauge(Box{col.x, zone.y, col.w, zone.h}, gauge);
    agentui::GaugeView view;
    view.fill = 420;
    view.pace = 500;
    view.tail = 700;
    view.figure = "42%";
    p.begin();
    agentui::drawGauge(canvas, gauge, view);
    p.end("gauge", gauge.gauge);
  }

  // Pips (eight agents: six and "+2"), page dots for three pages and for nine.
  {
    const Box zone = take(agentui::FOOT_H);
    const ag::Glyph* pips[] = {&ag::wait16,  &ag::work16, &ag::work16, &ag::done16,
                               &ag::error16, &ag::done16, &ag::work16, &ag::done16};
    const Box pb{col.x, zone.y, 208, zone.h};
    p.begin();
    agentui::drawPips(canvas, pb, pips, 8);
    p.end("pips", pb);
    const Box nine{col.right() - agentui::dotsSlotWidth(9), zone.y, agentui::dotsSlotWidth(9), zone.h};
    p.begin();
    agentui::drawPageDots(canvas, nine, 2, 9);
    p.end("dots", nine);
    const Box three{nine.x - agentui::GAP_ZONE - agentui::dotsSlotWidth(3), zone.y, agentui::dotsSlotWidth(3), zone.h};
    p.begin();
    agentui::drawPageDots(canvas, three, 1, 3);
    p.end("dots", three);
  }

  // Content that goes on: three lines of a command, the dog-ear at its bottom right.
  {
    const Box zone = take(3 * agentui::PITCH_FINE + agentui::UNIT);
    const Box text{col.x, zone.y, col.w, zone.h};
    const char* lines[] = {"cargo build --release --locked --target", " x86_64-unknown-linux-gnu &&",
                           " RUST_LOG=agentlink=debug ./target/"};
    p.begin();
    for (int i = 0; i < 3; ++i) {
      canvas.text(agentui::Font::Fine, text.x, text.y + i * agentui::PITCH_FINE, lines[i], strlen(lines[i]), true);
    }
    p.end("text", text);
    const Box ear = agentui::dogEar(text);
    p.begin();
    agentui::drawDogEar(canvas, ear);
    p.end("dogear", ear);
  }

  // The pet at home: the agents zone of Home, with the name, the title and the other agents.
  {
    const Box zone = take(agentui::LEAD_H + agentui::GAP_ZONE);
    const Box pet = agentui::petBox(Box{col.x, zone.y + agentui::UNIT, col.w, zone.h});
    p.begin();
    agentui::drawPet(canvas, pet, agentui::Mood::Alert, 2, false);
    p.end("pet", pet);
    const int x = col.x + agentui::INDENT_PET;
    p.begin();
    canvas.text(agentui::Font::ReadBold, x, zone.y + agentui::UNIT, "webapp", 6, true);
    canvas.text(agentui::Font::Read, x, zone.y + agentui::UNIT + agentui::PITCH_READ, "Run shell command", 17, true);
    const ag::Glyph* others[] = {&ag::work16, &ag::work16, &ag::done16};
    agentui::drawPips(canvas, Box{x, zone.y + 128, col.right() - x, agentui::PIP}, others, 3);
    p.end("agents", Box{col.x, zone.y, col.w, zone.h});
  }

  // The dock: four glyphs, the first chosen.
  {
    const Box zone = take(agentui::DOCK_H);
    agentui::DockLayout dock;
    agentui::layoutDock(zone, 4, dock);
    const ag::Glyph* glyphs[] = {&ag::library32, &ag::folder32, &ag::transfer32, &ag::gear32};
    p.begin();
    agentui::drawDock(canvas, dock, glyphs, 0);
    p.end("dock", dock.dock);
  }

  // The notice line and the bar: Deny, More, Allow held for 1 s.
  {
    const Box zone = take(agentui::FOOT_H + agentui::GAP + agentui::CELL_H);
    const Box notice = agentui::noticeLine(zone);
    p.begin();
    agentui::drawNotice(canvas, notice, &ag::hold24, "Hold to confirm");
    p.end("notice", notice);
    agentui::BarLayout bar;
    agentui::layoutBar(zone, bar);
    agentui::BarView view;
    view.cells[0] = agentui::CellView{&ag::cross48, nullptr, nullptr, false, false};
    view.cells[1] = agentui::CellView{&ag::more32, nullptr, nullptr, false, false};
    view.cells[2] = agentui::CellView{&ag::check48, nullptr, &ag::hold24, false, false};
    view.present[0] = view.present[1] = view.present[2] = true;
    p.begin();
    agentui::drawBar(canvas, bar, view);
    p.end("bar", bar.bar);
  }

  // The sheet with three rows: Always allow with its rule whole (chosen, held 1.5 s), Answer on the
  // PC, Read it all.
  {
    const bool tall[] = {true, false, false};
    const int h = 2 * agentui::UNIT + agentui::SHEET_TALL_H + 2 * agentui::ROW_H;
    const Box zone = take(h);
    agentui::SheetLayout sheet;
    agentui::layoutSheet(zone, 3, tall, sheet);
    agentui::SheetRow rows[3];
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
    agentui::drawSheet(canvas, sheet, rows, 0);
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
  std::vector<Scene> out;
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

std::vector<Scene> sheets() {
  Scene kit2{"kit2", -1};
  kit2.kit2 = true;
  kit2.height = KIT2_H;
  return {kit2};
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
  } else if (scene.legendPage >= 0) {
    drawLegendPage(canvas, X4PRO_AREA, scene.legendPage);
  }
}

}  // namespace scenes
