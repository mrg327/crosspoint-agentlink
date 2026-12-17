#include "AgentUi/Deck.h"

#include <AgentLink/Repaint.h>

#include <cstddef>
#include <cstring>

#include "AgentUi/Parts.h"
#include "AgentUi/Text.h"

namespace agentui {

namespace {

namespace ag = agentglyph;
using agentlink::Attention;
using agentlink::Session;

int clampInt(const int v, const int lo, const int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// A longer text is cut with an ellipsis, never silently (issue #9).
void copy(char* dst, const size_t cap, const char* src) { cutAtWord(src ? src : "", dst, cap); }

State stateOfSession(const Session& s, const Attention* att) {
  return sessionState(agentlink::shownState(s), att != nullptr);
}

// The agent's title, as Home's lead has it: what it asks, else what its turn is about (a job's
// command), else how it ended. An idle agent has none. `kind` gets the title's kind glyph or
// DECK_NO_KIND.
const char* titleOf(const Session& s, const Attention* att, uint8_t& kind) {
  kind = DECK_NO_KIND;
  if (att) {
    if (att->kind == AL_ATT_KIND_QUESTION) {
      kind = KIND_ASK;
      return att->questionCount > 0 ? att->questions[0].text : att->text;
    }
    kind = toolKind(s.tool, att->text);
    return att->title[0] ? att->title : att->text;
  }
  if (s.agent == AL_AGENT_SHELL) {
    kind = KIND_SHELL;
    return s.sum;
  }
  switch (agentlink::shownState(s)) {
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_START:
      return s.sum;
    case AL_SESS_STATE_DONE:
      return s.lp[0] ? s.lp : s.sum;
    case AL_SESS_STATE_ERROR:
      return s.er[0] ? s.er : (s.sum[0] ? s.sum : s.lp);
    default:
      return nullptr;
  }
}

void fillLead(DeckLead& out, const Session& s, const Attention* att, const DeckInputs& in) {
  const bool meta = in.privacy == AL_PRIVACY_META;
  out.sid = s.sid;
  out.rid = att ? att->rid : 0;
  out.state = stateOfSession(s, att);
  copy(out.name, sizeof(out.name), s.repo[0] ? s.repo : "?");
  out.onPc = agentlink::waitsOnPc(s, att != nullptr);
  if (out.onPc) {
    // Nothing to answer here: the PC's mark and the word say where.
    out.pcWhy = s.pcWhy;
    copy(out.title, sizeof(out.title), in.onPc);
    return;
  }
  const char* title = titleOf(s, att, out.kind);
  if (meta) return;
  copy(out.title, sizeof(out.title), title);
  // An approval's command or text under its title, when the title is not that text already.
  if (att && att->kind != AL_ATT_KIND_QUESTION && att->title[0]) copy(out.detail, sizeof(out.detail), att->text);
}

void fillRow(DeckRow& out, const Session& s, const Attention* att, const DeckInputs& in) {
  out.sid = s.sid;
  out.state = stateOfSession(s, att);
  copy(out.name, sizeof(out.name), s.repo[0] ? s.repo : "?");
  if (agentlink::waitsOnPc(s, att != nullptr)) {
    copy(out.line, sizeof(out.line), in.onPc);
    return;
  }
  uint8_t kind = DECK_NO_KIND;
  const char* title = titleOf(s, att, kind);
  if (in.privacy != AL_PRIVACY_META) copy(out.line, sizeof(out.line), title);
}

void fillUsage(DeckView& out, const DeckInputs& in) {
  for (int w = 0; w < 2; ++w) {
    const UsageRow r =
        in.usage ? usageRow(*in.usage, w == 0 ? UsageWindow::FiveHour : UsageWindow::Week, in.nowUnix) : UsageRow{};
    DockGauge& g = out.usage[w];
    g = DockGauge{};
    g.state = r.state;
    if (r.state == DockState::Resets || r.state == DockState::RunsOut) {
      g.fill = r.fill;
      g.pace = r.pace;
    }
  }
}

// What does not come from the model: the battery, the pin, Blot, the words.
void fillFixed(DeckView& out, const DeckInputs& in) {
  out.battery = in.battery;
  out.desk = in.desk;
  out.blot = in.blot;
  out.windowLabel[0] = in.windowLabel[0];
  out.windowLabel[1] = in.windowLabel[1];
}

}  // namespace

// ---- Usage

UsageRow usageRow(const agentlink::Usage& u, const UsageWindow window, const uint32_t now) {
  UsageRow r;
  if (u.at == 0) return r;  // never came
  r.state = DockState::Unknown;
  const bool five = window == UsageWindow::FiveHour;
  const uint8_t hasPct = five ? agentlink::USAGE_H5 : agentlink::USAGE_WK;
  const uint8_t hasReset = five ? agentlink::USAGE_H5R : agentlink::USAGE_WKR;
  const uint8_t hasRunOut = five ? agentlink::USAGE_H5O : agentlink::USAGE_WKO;
  const uint32_t span = five ? WINDOW_5H_S : WINDOW_WEEK_S;
  if (now == 0 || !(u.has & hasPct)) return r;
  if (now > u.at && now - u.at >= USAGE_STALE_S) return r;
  const uint32_t reset = (u.has & hasReset) ? (five ? u.h5r : u.wkr) : 0;
  if (reset != 0 && now >= reset) return r;
  r.state = DockState::Resets;
  r.pct = five ? u.h5 : u.wk;
  r.fill = static_cast<int16_t>(clampInt(r.pct, 0, 100) * 10);
  if (reset != 0) {
    r.resetAt = reset;
    r.toReset = reset - now;
    const uint32_t left = r.toReset > span ? span : r.toReset;
    r.pace = static_cast<int16_t>(1000 - static_cast<int>(static_cast<uint64_t>(left) * 1000 / span));
  }
  const uint32_t runOut = (u.has & hasRunOut) ? (five ? u.h5o : u.wko) : 0;
  if (runOut != 0 && (reset == 0 || runOut < reset)) {
    r.state = DockState::RunsOut;
    r.runOutAt = runOut;
    r.toRunOut = runOut > now ? runOut - now : 0;
  }
  return r;
}

// ---- The hero on its own

// ---- Build

bool leadHasContent(const DeckLead& lead) { return lead.title[0] || lead.detail[0] || lead.rid != 0; }

int deckRowsOn(const int page) { return page == 0 ? DECK_ROWS_FIRST : DECK_ROWS_LATER; }

int deckPages(const int sessions) {
  const int rows = sessions > 1 ? sessions - 1 : 0;
  if (rows <= DECK_ROWS_FIRST) return 1;
  return 1 + (rows - DECK_ROWS_FIRST + DECK_ROWS_LATER - 1) / DECK_ROWS_LATER;
}

void buildDeckView(const agentlink::Model* model, const DeckInputs& in, DeckView& out) {
  if (!model || !in.linked) {
    if (out.sessionCount > 0 && (out.link == DeckLink::Live || out.link == DeckLink::Lost) && !in.radioOff) {
      // The last content stays, under the lost band; usage is no longer trusted.
      out.link = DeckLink::Lost;
      for (DockGauge& g : out.usage) {
        if (g.state != DockState::None) g = DockGauge{DockState::Unknown};
      }
    } else {
      memset(static_cast<void*>(&out), 0, sizeof(out));
      out.link = in.radioOff ? DeckLink::Off : (in.paired ? DeckLink::Absent : DeckLink::Never);
      out.pages = 1;
      out.lead.kind = DECK_NO_KIND;
      for (DockGauge& g : out.usage) g = DockGauge{};
    }
    fillFixed(out, in);
    return;
  }
  // Every byte known, so allHash() can hash the struct whole.
  memset(static_cast<void*>(&out), 0, sizeof(out));
  fillFixed(out, in);
  out.link = DeckLink::Live;
  out.linkMark = in.linkMark;
  out.curate = in.curate;
  out.lead.kind = DECK_NO_KIND;
  copy(out.host, sizeof(out.host), in.host);

  uint8_t order[agentlink::MAX_SESSIONS];
  const size_t n = model->ordered(order, agentlink::MAX_SESSIONS);
  uint8_t live[agentlink::MAX_SESSIONS];
  int count = 0;
  for (size_t i = 0; i < n; ++i) {
    const Session& s = model->session(order[i]);
    if (s.state == AL_SESS_STATE_ENDED) continue;
    live[count] = order[i];
    out.sids[count] = s.sid;
    ++count;
  }
  out.sessionCount = static_cast<uint8_t>(count);
  for (size_t i = 0; i < model->attentionCount() && out.ridCount < agentlink::MAX_ATTENTIONS; ++i) {
    out.rids[out.ridCount++] = model->attention(i).rid;
  }
  out.waitCount = static_cast<uint8_t>(model->waitingCount() > 255 ? 255 : model->waitingCount());
  out.pages = static_cast<uint8_t>(deckPages(count));
  out.page = static_cast<uint8_t>(clampInt(in.page, 0, out.pages - 1));
  fillUsage(out, in);
  if (count == 0) return;

  const Session& ls = model->session(live[0]);
  out.hasLead = true;
  fillLead(out.lead, ls, model->attentionForSession(ls.sid), in);
  const int per = deckRowsOn(out.page);
  const int first = out.page == 0 ? 1 : 1 + DECK_ROWS_FIRST + (out.page - 1) * DECK_ROWS_LATER;
  for (int i = 0; i < per && first + i < count; ++i) {
    const Session& s = model->session(live[first + i]);
    fillRow(out.rows[i], s, model->attentionForSession(s.sid), in);
    ++out.rowCount;
  }
}

// ---- Hashes

uint32_t urgentHash(const DeckView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.link));
  h.byte(v.curate ? 1 : 0);
  // The set of sessions and which requests wait, in an order that does not depend on the rows'.
  uint32_t sids[DECK_MAX_SESSIONS];
  const int n = v.sessionCount < DECK_MAX_SESSIONS ? v.sessionCount : static_cast<int>(DECK_MAX_SESSIONS);
  for (int i = 0; i < n; ++i) {
    const uint32_t x = v.sids[i];
    int j = i;
    for (; j > 0 && sids[j - 1] > x; --j) sids[j] = sids[j - 1];
    sids[j] = x;
  }
  h.add(static_cast<uint32_t>(n));
  for (int i = 0; i < n; ++i) h.add(sids[i]);
  uint32_t rids[agentlink::MAX_ATTENTIONS];
  const int r = v.ridCount < agentlink::MAX_ATTENTIONS ? v.ridCount : static_cast<int>(agentlink::MAX_ATTENTIONS);
  for (int i = 0; i < r; ++i) {
    const uint32_t x = v.rids[i];
    int j = i;
    for (; j > 0 && rids[j - 1] > x; --j) rids[j] = rids[j - 1];
    rids[j] = x;
  }
  h.add(static_cast<uint32_t>(r));
  for (int i = 0; i < r; ++i) h.add(rids[i]);
  h.add(v.waitCount);
  h.add(v.hasLead ? v.lead.sid : 0u);
  // A lead's first content after it showed empty: once per lead (the latch only ever moves to it).
  h.add(v.leadFilled);
  return h.value();
}

uint32_t allHash(const DeckView& v) {
  // Every byte up to the pet: his stage and touches never ask for a paint.
  agentlink::Fnv h;
  h.add(&v, offsetof(DeckView, pet));
  return h.value();
}

uint32_t deskHash(const DeckView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.link));
  h.byte(static_cast<uint8_t>(v.linkMark));
  h.byte(static_cast<uint8_t>(v.desk));
  h.byte(v.page);
  h.byte(v.pages);
  h.add(urgentHash(v));
  if (v.hasLead) {
    h.byte(static_cast<uint8_t>(v.lead.state));
    h.byte(v.lead.kind);
    h.byte(v.lead.onPc ? 1 : 0);
    h.add(v.lead.name);
    h.add(v.lead.title);
    h.add(v.lead.detail);
  }
  // A one-line row of Desk mode draws no line.
  const bool lines = v.desk != DeskPin::On;
  h.byte(v.rowCount);
  for (int i = 0; i < v.rowCount && i < DECK_ROWS_MAX; ++i) {
    const DeckRow& r = v.rows[i];
    h.add(r.sid);
    h.byte(static_cast<uint8_t>(r.state));
    h.add(r.name);
    if (lines) h.add(r.line);
  }
  for (const DockGauge& g : v.usage) {
    h.byte(static_cast<uint8_t>(g.state));
    h.add(static_cast<uint32_t>(g.fill < 0 ? 0xFFFF : g.fill / DESK_USAGE_STEP));
  }
  h.byte(v.blot ? 1 : 0);
  return h.value();
}

// ---- Layout

void layoutDeck(const Box& area, const DeckView& view, DeckLayout& out) {
  out = DeckLayout{};
  const Box col = column(area);
  const int top = area.y;

  HeadSpec head;
  layoutHead(area, head, out.head);
  out.band = lostBand(out.head);

  out.lead = Box{col.x, top + DECK_LEAD_Y, col.w, LEAD_H};
  out.leadGlyph = Box{col.x, top + DECK_NAME_Y, GLYPH_COL, GLYPH_L};
  const int tx = col.x + INDENT_GLYPH;
  const int tw = col.right() - tx;
  out.name = Box{tx, top + DECK_NAME_Y, tw, PITCH_LABEL};
  for (int i = 0; i < 2; ++i) {
    out.title[i] = Box{tx, top + DECK_TITLE_Y + i * PITCH_LABEL, tw, PITCH_LABEL};
    out.detail[i] = Box{tx, top + DECK_DETAIL_Y + i * PITCH_FINE, tw, PITCH_FINE};
  }
  out.pet = petBox(Box{col.x, top + DECK_NAME_Y, PET, PET});
  out.beside = Box{col.x + INDENT_PET, top + DECK_NAME_Y, GLYPH_L, GLYPH_L};
  out.rule = ruleAt(area, top + DECK_RULE_Y);
  out.rowsZone = Box{col.x, top + DECK_ROWS_Y, col.w, DECK_FOOT_Y - DECK_ROWS_Y};
  out.foot = Box{col.x, top + DECK_FOOT_Y, col.w, FOOT_H};

  // The dock: the usage cell at the left, the Legend, the list's menu, the pin at the right edge.
  out.dock = Box{col.x, area.bottom() - DOCK_H, col.w, DOCK_H};
  out.usage = Box{col.x, out.dock.y, DECK_USAGE_W, DOCK_H};
  for (int w = 0; w < 2; ++w) {
    const int y = out.dock.y + UNIT + w * (PITCH_FINE + UNIT);
    out.usageLabel[w] = Box{col.x, y, DECK_USAGE_LABEL_W, PITCH_FINE};
    out.usageTrack[w] = Box{col.x + DECK_USAGE_LABEL_W, y, DECK_USAGE_W - DECK_USAGE_LABEL_W, PITCH_FINE};
  }
  out.legend = Box{col.x + DECK_LEGEND_X, out.dock.y, DOCK_CELL_W, DOCK_H};
  out.pin = Box{col.right() - DOCK_CELL_W, out.dock.y, DOCK_CELL_W, DOCK_H};
  out.pinShown = view.desk != DeskPin::None;
  out.curate = Box{col.x + DECK_CURATE_X, out.dock.y, DOCK_CELL_W, DOCK_H};
  out.curateShown = view.link == DeckLink::Live && view.curate && out.curate.right() <= out.pin.x;
  out.dockLive =
      view.link == DeckLink::Live && (view.usage[0].state != DockState::None || view.usage[1].state != DockState::None);
  out.tappable = view.link == DeckLink::Live;

  if (!view.hasLead || (view.link != DeckLink::Live && view.link != DeckLink::Lost)) return;
  out.leadShown = view.page == 0;
  const int rowH = view.desk == DeskPin::On ? ROW1_H : ROW_H;
  const int y0 = view.page == 0 ? out.rowsZone.y : out.lead.y;
  const int n = view.rowCount < deckRowsOn(view.page) ? view.rowCount : deckRowsOn(view.page);
  for (int i = 0; i < n; ++i) layoutRow(Box{col.x, y0 + i * rowH, col.w, rowH}, rowH, false, out.rows[i]);
  out.rowCount = static_cast<uint8_t>(n);
}

DeckHit hitDeck(const DeckLayout& l, const int x, const int y, int* row) {
  if (l.head.back.contains(x, y)) return DeckHit::Back;
  if (l.legend.contains(x, y)) return DeckHit::Legend;
  if (l.pinShown && l.pin.contains(x, y)) return DeckHit::Pin;
  if (l.curateShown && l.curate.contains(x, y)) return DeckHit::Curate;
  if (!l.tappable) return DeckHit::None;
  if (l.leadShown && l.lead.contains(x, y)) return DeckHit::Lead;
  for (int i = 0; i < l.rowCount; ++i) {
    if (l.rows[i].row.contains(x, y)) {
      if (row) *row = i;
      return DeckHit::Row;
    }
  }
  if (l.dockLive && l.usage.contains(x, y)) return DeckHit::Dock;
  return DeckHit::None;
}

// ---- Draw

namespace {

const Glyph* linkGlyph(const DeckView& v) {
  switch (v.link) {
    case DeckLink::Live:
      return v.linkMark == LinkMark::Ble ? &ag::bt24 : &ag::plug24;
    case DeckLink::Lost:
      // The link struck.
      return v.linkMark == LinkMark::Ble ? &ag::bt_off24 : &ag::monitor_off24;
    default:
      // The lead's place says why there is no link: said once (C3).
      return nullptr;
  }
}

// No agent to lead: Blot asleep with the link's glyph beside him, or the glyph alone in the glyph
// column. No sentence.
void drawEmpty(Canvas& c, const DeckLayout& l, const DeckView& v) {
  const Glyph* g = nullptr;
  switch (v.link) {
    case DeckLink::Off:
      g = &ag::bt_off48;
      break;
    case DeckLink::Never:
      g = &ag::bt48;
      break;
    case DeckLink::Absent:
      g = &ag::monitor_off48;
      break;
    default:
      // Linked and quiet: Blot alone, or the monitor with a check.
      if (!v.blot) g = &ag::monitor_ok48;
      break;
  }
  if (v.blot) {
    drawPet(c, l.pet, petMood(Mood::Asleep, v.pet), v.pet.stage, false);
    if (g) c.glyph(*g, l.beside.x, l.beside.y);
  } else if (g) {
    c.glyph(*g, l.leadGlyph.x, l.leadGlyph.y);
  }
}

void drawLead(Canvas& c, const DeckLayout& l, const DeckLead& lead) {
  glyphMid(c, stateGlyph<48>(lead.state), l.leadGlyph);
  textLeft(c, Font::LabelBold, l.name, lead.name);
  int indent = 0;
  const Glyph* k = lead.onPc ? &ag::monitor24 : (lead.kind != DECK_NO_KIND ? &kindGlyph<24>(lead.kind) : nullptr);
  if (k) {
    c.glyph(*k, l.title[0].x, l.title[0].y + (l.title[0].h - k->size) / 2);
    indent = k->size + GAP;
  }
  // With a detail the title keeps one line and the detail has two; else the title has two.
  const bool detail = lead.detail[0] != '\0';
  textLines(c, Font::Label, l.title, detail ? 1 : 2, indent, lead.title);
  if (detail) textLines(c, Font::Fine, l.detail, 2, 0, lead.detail);
}

void drawDock(Canvas& c, const DeckLayout& l, const DeckView& v) {
  for (int w = 0; w < 2; ++w) {
    textLeft(c, Font::Fine, l.usageLabel[w], v.windowLabel[w]);
    // A gauge without its figure: never received and not trusted are an empty track.
    GaugeLayout g;
    g.gauge = l.usageTrack[w];
    g.track = l.usageTrack[w];
    GaugeView gv;
    const DockGauge& u = v.usage[w];
    if (u.state == DockState::Resets || u.state == DockState::RunsOut) {
      gv.fill = u.fill;
      gv.pace = u.pace;
      if (u.state == DockState::RunsOut) gv.tail = 1000;
    }
    drawGauge(c, g, gv);
  }
  glyphMid(c, ag::legend32, l.legend);
  if (l.curateShown) glyphMid(c, ag::curate32, l.curate);
  if (l.pinShown) {
    glyphMid(c, ag::pin32, l.pin);
    if (v.desk == DeskPin::On) c.fill(underline(l.pin, ag::pin32.size));
  }
}

}  // namespace

bool deckShowsPet(const DeckView& v) { return v.blot && !v.hasLead && v.link != DeckLink::Lost; }

void drawDeck(Canvas& c, const DeckLayout& l, const DeckView& v) {
  HeadView head;
  head.back = &ag::back24;
  head.glyph = linkGlyph(v);
  head.name = v.link == DeckLink::Live || v.link == DeckLink::Lost ? v.host : nullptr;
  head.battery = v.battery;
  drawHead(c, l.head, head);
  if (v.link == DeckLink::Lost) drawLostBand(c, l.band);

  if (!v.hasLead || (v.link != DeckLink::Live && v.link != DeckLink::Lost)) {
    drawEmpty(c, l, v);
  } else {
    if (l.leadShown) drawLead(c, l, v.lead);
    if (l.leadShown && l.rowCount > 0) drawRule(c, l.rule);
    const bool desk = v.desk == DeskPin::On;
    for (int i = 0; i < l.rowCount; ++i) {
      const DeckRow& r = v.rows[i];
      RowView rv;
      rv.glyph = &stateGlyph<32>(r.state);
      rv.name = r.name;
      rv.line = r.line;
      if (desk) rv.nameFont = Font::ReadBold;
      drawRow(c, l.rows[i], rv);
    }
    drawPageDots(c, l.foot, v.page, v.pages);
  }
  drawDock(c, l, v);
}

}  // namespace agentui
