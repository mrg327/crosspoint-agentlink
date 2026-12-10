// The calm rules of REFINE.md 2 that a test can check (those marked T), over the recorded drawing
// calls of every preview scene. A scene is checked once it is converted to the second pass and listed
// in CONVERTED with its budget of marks and its zones; every other scene only prints its numbers.
#include <AgentUi/Parts.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "ColophonScenes.h"
#include "DeckScenes.h"
#include "FocusScenes.h"
#include "HomeScenes.h"
#include "PulseScenes.h"
#include "RecordCanvas.h"
#include "ReviewScenes.h"
#include "Scenes.h"

using agentui::Box;
using agentui::Font;
using Kind = RecordCanvas::Kind;
namespace v2 = agentui::v2;
namespace ag = agentglyph;

namespace {

// What a converted scene tells the test about itself.
struct CalmZones {
  std::vector<Box> content;  // a message, a command, code, a book, the map, the Legend's rows: no marks
  std::vector<Box> heads;    // a head's own slots place its text (C6 does not apply)
  std::vector<Box> agents;   // one box an agent: a state glyph at most once in each (C3)
  std::vector<Box> covers;   // a book's cover may be framed (C8)
  std::vector<Box> zones;    // the screen's zones, equal across its scenes (C7)
  int rows = 0;              // list rows drawn: each adds the screen's marks a row to its budget (C2)
};

struct Converted {
  const char* scene;
  const char* screen;  // scenes of one screen share their zones (C7)
  int budget;          // marks (C2)
  bool kitSheet;       // a sheet of parts side by side: no focal point (C1) and no stable zones (C7)
  void (*zonesOf)(const std::string& scene, CalmZones& out);
  int perRow = 0;  // marks a list row adds to the budget (C2)
};

void kit2Zones(const std::string&, CalmZones& out) {
  RecordCanvas canvas;
  std::vector<scenes::KitPart> parts;
  scenes::drawKit2(canvas, scenes::KIT2_AREA, &parts);
  for (const auto& p : parts) {
    if (p.name == "head" || p.name == "slim") out.heads.push_back(p.box);
    if (p.name == "text") out.content.push_back(p.box);
    out.zones.push_back(p.box);
  }
}

// Home's zones are the same in every scene (HomeTest holds it), so they come from an empty view.
void homeZones(const std::string&, CalmZones& out) {
  agentui::HomeView view;
  agentui::HomeLayout l;
  agentui::layoutHome(scenes::X4PRO_AREA, view, l);
  out.heads.push_back(l.head.head);
  out.content.push_back(l.cover);  // the book's own cover (a stand-in in the scenes)
  out.covers.push_back(l.cover);
  out.agents.push_back(Box{l.agents.x, l.agents.y, l.agents.w, l.lead.h});  // the lead; the pips are others
  out.zones = {l.head.head, l.agents, l.rules[0], l.book, l.rules[1], l.recent, l.dock.dock};
}

constexpr int HOME_BUDGET = 28;

// The Deck's zones are the same in every scene (DeckTest holds the lead's); the agents are the lead
// and the rows the scene draws.
void deckZones(const std::string& scene, CalmZones& out) {
  const auto sc = scenes::makeDeckScene(scene);
  RecordCanvas canvas;
  agentui::DeckView view;
  agentui::DeckLayout l;
  scenes::drawDeckScene(*sc, canvas, &view, &l);
  out.heads.push_back(l.head.head);
  if (l.leadShown) out.agents.push_back(l.lead);
  for (int i = 0; i < l.rowCount; ++i) out.agents.push_back(l.rows[i].row);
  out.rows = l.rowCount;
  out.zones = {l.head.head, l.lead, l.rule, l.rowsZone, l.foot, l.dock, l.usage, l.legend, l.pin};
}

// Gauges: the head, the two windows, the rule; a row an agent.
void gaugesZones(const std::string& scene, CalmZones& out) {
  const auto sc = scenes::makeDeckScene(scene);
  RecordCanvas canvas;
  agentui::GaugesView view;
  agentui::GaugesLayout l;
  scenes::drawGaugesScene(*sc, canvas, &view, &l);
  out.heads.push_back(l.head.head);
  for (int i = 0; i < l.agentCount; ++i) out.agents.push_back(l.agents[i]);
  out.rows = l.agentCount;
  out.zones = {l.head.head, l.gauges[0].gauge, l.tags[0], l.gauges[1].gauge, l.tags[1], l.rule};
}

// Focus's Request page: the head, the title row, the note, the content block, the notice line, the
// bar. The request's text, question and summary are content. With the sheet open, everything above it
// is the page under it, so the sheet's budget counts the sheet's own marks.
void focusZones(const std::string& scene, CalmZones& out) {
  const auto sc = scenes::makeFocusScene(scene);
  RecordCanvas canvas;
  agentui::FocusLayout l;
  scenes::drawFocusScene(*sc, canvas, &l);
  out.heads.push_back(l.head.head);
  if (sc->view.sheet && l.sheet.count > 0) {
    out.content.push_back(Box{l.head.head.x, l.head.head.y, l.head.head.w, l.sheet.sheet.y - l.head.head.y});
  } else {
    // The request's own words: its text, its question, a form's answers so far.
    for (const Box& b : {l.content, l.question}) {
      if (!b.empty()) out.content.push_back(b);
    }
  }
  out.zones = {l.head.head, l.titleRow, l.note, l.block, l.notice, l.bar.bar};
}

constexpr int FOCUS_BUDGET = 14;
constexpr int SHEET_BUDGET = 12;

// Focus's Now page: the head, the state block, the content block, the notice line, the bar. The
// message, the question or the error is content. With the sheet open, everything above it is the page
// under it.
void focusNowZones(const std::string& scene, CalmZones& out) {
  const auto sc = scenes::makeFocusScene(scene);
  RecordCanvas canvas;
  agentui::FocusLayout l;
  scenes::drawFocusScene(*sc, canvas, &l);
  out.heads.push_back(l.head.head);
  if (sc->view.sheet && l.sheet.count > 0) {
    out.content.push_back(Box{l.head.head.x, l.head.head.y, l.head.head.w, l.sheet.sheet.y - l.head.head.y});
  } else if (!l.content.empty()) {
    out.content.push_back(l.content);
  }
  out.agents.push_back(l.state);
  out.zones = {l.head.head, l.state, l.block, l.notice, l.bar.bar};
}

// Details: the head, the four tag lines, the rule, the map, the foot line. The map is content.
void focusTrailZones(const std::string& scene, CalmZones& out) {
  const auto sc = scenes::makeFocusScene(scene);
  RecordCanvas canvas;
  agentui::FocusLayout l;
  scenes::drawFocusScene(*sc, canvas, &l);
  out.heads.push_back(l.head.head);
  out.content.push_back(l.grid);
  out.zones = {l.head.head};
  for (const Box& b : l.tagLines) out.zones.push_back(b);
  out.zones.push_back(l.rule);
  out.zones.push_back(l.grid);
  out.zones.push_back(l.trailFoot);
}

// Review: the head, the path line, the lines (content), the foot line and the notice line, the bar.
void reviewZones(const std::string& scene, CalmZones& out) {
  const auto sc = scenes::makeReviewScene(scene);
  RecordCanvas canvas;
  agentui::ReviewLayout l;
  scenes::drawReviewScene(*sc, canvas, &l);
  out.heads.push_back(l.head.head);
  out.content.push_back(l.text);
  out.zones = {l.head.head, l.path, l.foot, l.notice, l.bar.bar};
}

constexpr int REVIEW_BUDGET = 12;

// The Legend: its lines and settings rows are the page's content; beside them, the head.
void legendZones(const std::string& scene, CalmZones& out) {
  agentui::LegendLayout l;
  agentui::layoutLegend(scenes::X4PRO_AREA, std::stoi(scene.substr(scene.find('-') + 1)) - 1, l);
  out.heads.push_back(l.head.head);
  out.content.push_back(l.list);
  out.zones = {l.head.head, l.list};
}

constexpr int LEGEND_BUDGET = 8;

// The Colophon: the dial (with Blot in its hub) is the page's picture; under it the counts, the
// figures and the week. It has no head.
void colophonZones(const std::string& scene, CalmZones& out) {
  const auto sc = scenes::makeColophonScene(scene);
  RecordCanvas canvas;
  agentui::ColophonLayout l;
  scenes::drawColophonScene(*sc, canvas, nullptr, &l);
  out.content.push_back(l.dial);
  out.zones = {l.dial, l.counts, l.figures, l.week};
}

// Two counts and three figures (a glyph and a text each), seven pips and the run: eighteen.
constexpr int COLOPHON_BUDGET = 18;

// Pulse: a book page with the running head. The book's lines are content; the head is one agent
// (its pips are the others). The marks off keep no band, so the page starts higher: its own screen.
void pulseZones(const std::string& scene, CalmZones& out) {
  const auto sc = scenes::makePulseScene(scene);
  agentui::v2::HeadLayout l;
  agentui::layoutPulse(scenes::X4PRO_AREA, l);
  out.heads.push_back(l.head);
  out.content.push_back(scenes::bookText(*sc));
  out.agents.push_back(Box{l.head.x, l.head.y, l.pips.x - l.head.x, l.head.h});
  out.zones = {l.head, l.glyph, l.name, l.pips, l.rule, scenes::bookText(*sc)};
}

// A state glyph, the name, the title, four pips and "+n".
constexpr int PULSE_BUDGET = 8;

constexpr int NOW_BUDGET = 20;
constexpr int TRAIL_BUDGET = 22;

constexpr int DECK_BUDGET = 12;
constexpr int DECK_PER_ROW = 3;
constexpr int GAUGES_BUDGET = 10;
constexpr int GAUGES_PER_ROW = 2;

// The converted scenes. A stream that converts a screen adds its scenes here.
const Converted CONVERTED[] = {
    {"kit2", "kit2", 67, true, kit2Zones},
    {"home-request", "home", HOME_BUDGET, false, homeZones},
    {"home-question", "home", HOME_BUDGET, false, homeZones},
    {"home-working", "home", HOME_BUDGET, false, homeZones},
    {"home-done", "home", HOME_BUDGET, false, homeZones},
    {"home-failed", "home", HOME_BUDGET, false, homeZones},
    {"home-quiet", "home", HOME_BUDGET, false, homeZones},
    {"home-unpaired", "home", HOME_BUDGET, false, homeZones},
    {"home-nopc", "home", HOME_BUDGET, false, homeZones},
    {"home-btoff", "home", HOME_BUDGET, false, homeZones},
    {"home-lost", "home", HOME_BUDGET, false, homeZones},
    {"home-nobook", "home", HOME_BUDGET, false, homeZones},
    {"home-first", "home", HOME_BUDGET, false, homeZones},
    {"home-plain", "home", HOME_BUDGET, false, homeZones},
    {"home-keys", "home", HOME_BUDGET, false, homeZones},
    {"home-many", "home", HOME_BUDGET, false, homeZones},
    {"deck-request", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-question", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-working", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-done-tall", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-error", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-job", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-12", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-12-p2", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-lost", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-empty", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-never", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-nopc", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-btoff", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-blot", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-meta", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-desk", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"deck-nousage", "deck", DECK_BUDGET, false, deckZones, DECK_PER_ROW},
    {"gauges", "gauges", GAUGES_BUDGET, false, gaugesZones, GAUGES_PER_ROW},
    {"gauges-unknown", "gauges", GAUGES_BUDGET, false, gaugesZones, GAUGES_PER_ROW},
    {"gauges-lost", "gauges", GAUGES_BUDGET, false, gaugesZones, GAUGES_PER_ROW},
    {"focus-request-diff", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-request-plan", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-request-command", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-request-norule", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-request-loading", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-options", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-question", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-form", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-form-summary", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-rule-wide", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-rule-locked", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-refused", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-notice", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-handed", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-lost", "focus", FOCUS_BUDGET, false, focusZones},
    {"focus-sheet", "focus", SHEET_BUDGET, false, focusZones},
    {"focus-sheet-locked", "focus", SHEET_BUDGET, false, focusZones},
    {"focus-now-working", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-done-ask", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-queued", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-job", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-job-ended", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-error", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-meta", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-refused", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-onpc", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-failed", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-now-sheet", "focus-now", NOW_BUDGET, false, focusNowZones},
    {"focus-trail-small", "focus-trail", TRAIL_BUDGET, false, focusTrailZones},
    {"focus-trail-full", "focus-trail", TRAIL_BUDGET, false, focusTrailZones},
    {"focus-trail-empty", "focus-trail", TRAIL_BUDGET, false, focusTrailZones},
    {"focus-trail-picked", "focus-trail", TRAIL_BUDGET, false, focusTrailZones},
    {"review-diff-1", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-diff-last", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-plan", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-text", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-message-last", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-cleared", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-loading", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-refused", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-lost", "review", REVIEW_BUDGET, false, reviewZones},
    {"review-hint", "review", REVIEW_BUDGET, false, reviewZones},
    {"legend-1", "legend", LEGEND_BUDGET, false, legendZones},
    {"legend-2", "legend", LEGEND_BUDGET, false, legendZones},
    {"legend-3", "legend", LEGEND_BUDGET, false, legendZones},
    {"legend-4", "legend", LEGEND_BUDGET, false, legendZones},
    {"legend-5", "legend", LEGEND_BUDGET, false, legendZones},
    {"colophon-day", "colophon", COLOPHON_BUDGET, false, colophonZones},
    {"colophon-busy", "colophon", COLOPHON_BUDGET, false, colophonZones},
    {"colophon-alert", "colophon", COLOPHON_BUDGET, false, colophonZones},
    {"colophon-failed", "colophon", COLOPHON_BUDGET, false, colophonZones},
    {"colophon-first", "colophon", COLOPHON_BUDGET, false, colophonZones},
    {"pulse-page", "pulse", PULSE_BUDGET, false, pulseZones},
    {"pulse-pips", "pulse", PULSE_BUDGET, false, pulseZones},
    {"pulse-request", "pulse", PULSE_BUDGET, false, pulseZones},
    {"pulse-request-more", "pulse", PULSE_BUDGET, false, pulseZones},
    {"pulse-done", "pulse", PULSE_BUDGET, false, pulseZones},
    {"pulse-error", "pulse", PULSE_BUDGET, false, pulseZones},
    {"pulse-overlay", "pulse-overlay", PULSE_BUDGET, false, pulseZones},
};

const Converted* convertedOf(const std::string& name) {
  for (const Converted& c : CONVERTED) {
    if (name == c.scene) return &c;
  }
  return nullptr;
}

bool isLarge(const RecordCanvas::Op& op) {
  return op.kind == Kind::Glyph && op.glyph->size >= 44 && op.glyph->size < v2::PET;
}
bool isPet(const RecordCanvas::Op& op) { return op.kind == Kind::Glyph && op.glyph->size >= v2::PET; }
bool isFrame(const RecordCanvas::Op& op) { return op.kind == Kind::Frame || op.kind == Kind::RoundFrame; }
bool isDisc(const RecordCanvas::Op& op) { return op.box.w == op.box.h && op.radius * 2 == op.box.w; }
bool isUnderline(const RecordCanvas::Op& op) {
  return op.kind == Kind::Fill && op.ink && op.box.w == v2::GLYPH_M && op.box.h == v2::W_HEAVY;
}
bool within(const std::vector<Box>& boxes, const Box& b) {
  for (const Box& o : boxes) {
    if (o.encloses(b)) return true;
  }
  return false;
}
bool overlapY(const Box& a, const Box& b) { return a.y < b.bottom() && b.y < a.bottom(); }

// The state glyphs, the first pass's sizes and the second's: one agent shows each at most once.
bool isStateGlyph(const ag::Glyph* g) {
  static const ag::Glyph* const STATES[] = {
      &ag::wait28,  &ag::wait36,  &ag::wait44,  &ag::wait52,  &ag::work28,  &ag::work36,  &ag::work44,  &ag::work52,
      &ag::done28,  &ag::done36,  &ag::done44,  &ag::done52,  &ag::error28, &ag::error36, &ag::error44, &ag::error52,
      &ag::idle28,  &ag::idle36,  &ag::idle44,  &ag::idle52,  &ag::wait16,  &ag::wait24,  &ag::wait32,  &ag::wait48,
      &ag::work16,  &ag::work24,  &ag::work32,  &ag::work48,  &ag::done16,  &ag::done24,  &ag::done32,  &ag::done48,
      &ag::error16, &ag::error24, &ag::error32, &ag::error48, &ag::idle16,  &ag::idle24,  &ag::idle32,  &ag::idle48,
  };
  for (const ag::Glyph* s : STATES) {
    if (s == g) return true;
  }
  return false;
}

struct Stats {
  int texts = 0;
  int glyphs = 0;
  int frames = 0;
  int hatches = 0;
  int marks = 0;                   // C2: text runs and glyphs outside the content, the pet as three
  int large = 0;                   // glyphs of the answer size (44 to 52 px in the first pass, 48 in the second;
                                   // the pet's face is part of him)
  int heavy = 0;                   // 4 px frames and underlines
  std::vector<std::string> style;  // weights, radii, fonts, hatches (REFINE.md 3.2 to 3.5, C5)
  std::vector<std::string> calm;   // C1, C3, C5, C6, C8, C9
};

void fault(std::vector<std::string>& out, const char* rule, const RecordCanvas::Op& op, const char* what) {
  char buf[160];
  snprintf(buf, sizeof(buf), "%s: %s at %d,%d %dx%d", rule, what, op.box.x, op.box.y, op.box.w, op.box.h);
  out.emplace_back(buf);
}

Stats measure(const RecordCanvas& canvas, const Box& area, const CalmZones& z) {
  Stats s;
  const Box col = v2::column(area);
  const auto& ops = canvas.ops();
  std::vector<Box> pets, framed, cells;
  for (const auto& op : ops) {
    if (isPet(op)) pets.push_back(op.box);
    if (op.kind == Kind::RoundFrame || (op.kind == Kind::RoundFill && op.ink && !isDisc(op))) {
      framed.push_back(op.box);
      if (op.box.h == v2::CELL_H) cells.push_back(op.box);
    }
  }
  std::vector<const RecordCanvas::Op*> large;
  std::map<std::pair<int, const ag::Glyph*>, int> statesSeen;
  for (const auto& op : ops) {
    // Counts.
    if (op.kind == Kind::Text) ++s.texts;
    if (op.kind == Kind::Glyph) ++s.glyphs;
    if (isFrame(op)) ++s.frames;
    if (op.kind == Kind::Hatch) ++s.hatches;
    if ((op.kind == Kind::Text || op.kind == Kind::Glyph) && !within(z.content, op.box)) {
      if (isPet(op)) {
        s.marks += 3;
      } else if (!within(pets, op.box)) {
        ++s.marks;
      }
    }
    if (isLarge(op) && !within(pets, op.box)) large.push_back(&op);  // not the pet's face
    if ((isFrame(op) && op.weight == v2::W_HEAVY) || isUnderline(op)) ++s.heavy;

    // Style: two weights, one radius, three sizes.
    if ((isFrame(op) || op.kind == Kind::Line) && op.weight != v2::W_LINE && op.weight != v2::W_HEAVY) {
      fault(s.style, "line", op, ("a " + std::to_string(op.weight) + " px stroke").c_str());
    }
    if ((op.kind == Kind::RoundFill || op.kind == Kind::RoundFrame) && op.radius != v2::RADIUS && !isDisc(op)) {
      fault(s.style, "corner", op, ("radius " + std::to_string(op.radius)).c_str());
    }
    if (op.kind == Kind::Text && (op.font == Font::Title || op.font == Font::Tiny)) {
      fault(s.style, "type", op, ("\"" + op.text + "\" outside Read, Label and Fine").c_str());
    }
    // C5: a hatch is the lost band (UNIT high across the column under a head) or a gauge's tail
    // (GAUGE_FILL_H high, centred on a track that spans it); in the content, the Legend's sample of one.
    if (op.kind == Kind::Hatch && !within(z.content, op.box)) {
      bool band = op.box.h == v2::UNIT && op.box.x == col.x && op.box.w == col.w;
      if (band) {
        bool underHead = false;
        for (const Box& h : z.heads) underHead = underHead || h.bottom() == op.box.y;
        band = underHead;
      }
      bool tail = false;
      if (op.box.h == v2::GAUGE_FILL_H) {
        for (const auto& t : ops) {
          if (t.kind == Kind::Fill && t.box.h == v2::W_LINE && t.box.x <= op.box.x && t.box.right() >= op.box.right() &&
              2 * t.box.y + t.box.h == 2 * op.box.y + op.box.h) {
            tail = true;
          }
        }
      }
      if (!band && !tail) fault(s.style, "hatch", op, "a hatch outside the lost band and a gauge's tail");
    }

    // C1: a 4 px line is never a stroke of its own.
    if (op.kind == Kind::Line && op.weight == v2::W_HEAVY) fault(s.calm, "C1", op, "a 4 px line");
    // C3: a state glyph once an agent.
    if (op.kind == Kind::Glyph && isStateGlyph(op.glyph) && !within(pets, op.box)) {  // not the pet's mark
      for (size_t a = 0; a < z.agents.size(); ++a) {
        if (z.agents[a].encloses(op.box) && ++statesSeen[{static_cast<int>(a), op.glyph}] == 2) {
          fault(s.calm, "C3", op, "the same state twice for one agent");
        }
      }
    }
    // C5: zero draws nothing.
    if (op.kind == Kind::Text && (op.text == "0" || op.text == "0%")) fault(s.calm, "C5", op, "a zero");
    // C6: one column. Outside a head, a framed thing and the content, text starts on the column's
    // edge or an indent, ends on its right edge, or follows a glyph (a tag's word, the pips' "+n").
    if (op.kind == Kind::Text && !within(z.heads, op.box) && !within(framed, op.box) && !within(z.content, op.box)) {
      const int in = op.box.x - col.x;
      bool ok = in == 0 || in == v2::INDENT_GLYPH || in == v2::INDENT_PET || in == v2::INDENT_COVER ||
                op.box.right() == col.right();
      for (const auto& g : ops) {
        if (g.kind == Kind::Glyph && overlapY(g.box, op.box) && op.box.x >= g.box.right() &&
            op.box.x <= g.box.right() + v2::GAP_ZONE) {
          ok = true;
        }
      }
      if (!ok) fault(s.calm, "C6", op, ("\"" + op.text + "\" off the column's edges and indents").c_str());
    }
    // C8: only cells, option rows, the sheet, a cover and the page dots are framed (and the battery,
    // a small mark).
    if (isFrame(op)) {
      const bool ok = (op.kind == Kind::RoundFrame && (op.radius == v2::RADIUS || isDisc(op))) ||
                      (op.box.w <= v2::GLYPH_M && op.box.h <= v2::GLYPH_S) || within(z.covers, op.box);
      if (!ok) fault(s.calm, "C8", op, "a frame round something that is not pressed");
    }
    // C9: a word in a cell is never cut.
    if (op.kind == Kind::Text && within(cells, op.box)) {
      const std::string& t = op.text;
      const bool cut = (t.size() >= 3 && t.compare(t.size() - 3, 3, "...") == 0) ||
                       (t.size() >= 3 && t.compare(t.size() - 3, 3, "\xE2\x80\xA6") == 0);
      if (cut) fault(s.calm, "C9", op, ("\"" + t + "\" cut in a cell").c_str());
    }
  }
  s.large = static_cast<int>(large.size());
  // C1: at most two answer-size glyphs, in one zone; beside the pet at most one.
  if (large.size() > 2) fault(s.calm, "C1", *large[2], "a third 48 px glyph");
  if (large.size() == 2 && !overlapY(large[0]->box, large[1]->box)) {
    fault(s.calm, "C1", *large[1], "two 48 px glyphs in two zones");
  }
  if (!pets.empty() && large.size() > 1) fault(s.calm, "C1", *large[1], "a second 48 px glyph beside the pet");
  return s;
}

struct SceneRun {
  scenes::Scene scene;
  RecordCanvas canvas;
  CalmZones zones;
  Stats stats;
  const Converted* converted = nullptr;
};

std::vector<SceneRun>& runs() {
  static std::vector<SceneRun> all = [] {
    std::vector<SceneRun> out;
    for (const scenes::Scene& scene : scenes::all()) {
      SceneRun r;
      r.scene = scene;
      scenes::draw(scene, r.canvas);
      r.converted = convertedOf(scene.name);
      if (r.converted) r.converted->zonesOf(scene.name, r.zones);
      r.stats = measure(r.canvas, scenes::areaOf(scene), r.zones);
      out.push_back(std::move(r));
    }
    return out;
  }();
  return all;
}

}  // namespace

TEST(Calm, EveryHomeSceneIsConverted) {
  for (const std::string& name : scenes::homeSceneNames()) EXPECT_TRUE(convertedOf(name)) << name;
}

TEST(Calm, EveryDeckAndGaugesSceneIsConverted) {
  for (const std::string& name : scenes::deckSceneNames()) EXPECT_TRUE(convertedOf(name)) << name;
}

TEST(Calm, EveryReviewSceneIsConverted) {
  for (const std::string& name : scenes::reviewSceneNames()) EXPECT_TRUE(convertedOf(name)) << name;
}

TEST(Calm, EveryLegendPageIsConverted) {
  for (int p = 1; p <= agentui::legendPages(scenes::X4PRO_AREA); ++p) {
    EXPECT_TRUE(convertedOf("legend-" + std::to_string(p))) << p;
  }
}

TEST(Calm, EveryColophonSceneIsConverted) {
  for (const std::string& name : scenes::colophonSceneNames()) EXPECT_TRUE(convertedOf(name)) << name;
}

TEST(Calm, EveryPulseSceneIsConverted) {
  for (const std::string& name : scenes::pulseSceneNames()) EXPECT_TRUE(convertedOf(name)) << name;
}

TEST(Calm, ConvertedScenesExist) {
  for (const Converted& c : CONVERTED) {
    bool found = false;
    for (const SceneRun& r : runs()) found = found || r.scene.name == c.scene;
    EXPECT_TRUE(found) << c.scene;
  }
}

TEST(Calm, EveryScenePrintsItsNumbers) {
  printf("%-28s %5s %5s %6s %6s %7s %5s %5s %5s %5s\n", "scene", "marks", "texts", "glyphs", "frames", "hatches",
         "large", "heavy", "style", "calm");
  for (const SceneRun& r : runs()) {
    const Stats& s = r.stats;
    printf("%-28s %5d %5d %6d %6d %7d %5d %5d %5zu %5zu%s\n", r.scene.name.c_str(), s.marks, s.texts, s.glyphs,
           s.frames, s.hatches, s.large, s.heavy, s.style.size(), s.calm.size(), r.converted ? "  (converted)" : "");
  }
}

TEST(Calm, ConvertedScenesKeepTheStyle) {
  for (const SceneRun& r : runs()) {
    if (!r.converted) continue;
    SCOPED_TRACE(r.scene.name);
    for (const std::string& f : r.stats.style) ADD_FAILURE() << f;
  }
}

TEST(Calm, ConvertedScenesKeepTheCalmRules) {
  for (const SceneRun& r : runs()) {
    if (!r.converted) continue;
    SCOPED_TRACE(r.scene.name);
    for (const std::string& f : r.stats.calm) {
      // C1 does not apply to a sheet of parts drawn side by side.
      if (r.converted->kitSheet && f.rfind("C1", 0) == 0) continue;
      ADD_FAILURE() << f;
    }
  }
}

TEST(Calm, ConvertedScenesKeepTheirBudgetOfMarks) {
  for (const SceneRun& r : runs()) {
    if (!r.converted) continue;
    EXPECT_LE(r.stats.marks, r.converted->budget + r.converted->perRow * r.zones.rows) << r.scene.name;
  }
}

TEST(Calm, ScenesOfOneScreenShareTheirZones) {
  std::map<std::string, const SceneRun*> first;
  for (const SceneRun& r : runs()) {
    if (!r.converted || r.converted->kitSheet) continue;
    const auto [it, fresh] = first.emplace(r.converted->screen, &r);
    if (fresh) continue;
    const auto& a = it->second->zones.zones;
    const auto& b = r.zones.zones;
    ASSERT_EQ(a.size(), b.size()) << r.scene.name << " against " << it->second->scene.name;
    for (size_t i = 0; i < a.size(); ++i) {
      EXPECT_TRUE(a[i].x == b[i].x && a[i].y == b[i].y && a[i].w == b[i].w && a[i].h == b[i].h)
          << r.scene.name << " zone " << i;
    }
  }
}
