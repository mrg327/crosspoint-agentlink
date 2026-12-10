#include "AgentUi/Home.h"

#include <AgentLink/Repaint.h>

#include <cstddef>
#include <cstdio>
#include <cstring>

#include "AgentUi/Parts.h"
#include "AgentUi/Text.h"

namespace agentui {

namespace {

namespace ag = agentglyph;
using agentlink::Attention;
using agentlink::Session;

int lineH(const Font f) { return LINE_H[static_cast<int>(f)]; }

void copy(char* dst, const size_t cap, const char* src) {
  if (!src) {
    dst[0] = '\0';
    return;
  }
  agentlink::copyText(dst, cap, src, strlen(src));
}

// What does not come from the model: the battery, Blot, the books, the dock, the words.
void fillFixed(HomeView& out, const HomeInputs& in) {
  out.battery = in.deck.battery;
  out.blot = in.deck.blot;
  out.dockSel = in.dockSel;
  out.dockCount = in.dockCount > HOME_DOCK_MAX ? HOME_DOCK_MAX : in.dockCount;
  for (int i = 0; i < HOME_DOCK_MAX; ++i) out.dock[i] = i < out.dockCount ? in.dock[i] : HomeDock::Library;
  if (in.shelf) {
    out.shelf = *in.shelf;
  } else {
    memset(static_cast<void*>(&out.shelf), 0, sizeof(out.shelf));
  }
  out.searching = in.deck.searching;
  out.noBook = in.noBook;
  out.windowLabel[0] = in.deck.windowLabel[0];
  out.windowLabel[1] = in.deck.windowLabel[1];
}

// The tally a session counts in, -1 for an idle one.
int tallyOf(const Look look) {
  switch (look) {
    case Look::NeedsYou:
    case Look::Asks:
      return 0;
    case Look::Working:
      return 1;
    case Look::Done:
      return 2;
    case Look::Failed:
      return 3;
    default:
      return -1;
  }
}

constexpr Look TALLY_LOOK[HOME_TALLIES] = {Look::NeedsYou, Look::Working, Look::Done, Look::Failed};

}  // namespace

// ---- Build

void buildHomeView(const agentlink::Model* model, const HomeInputs& in, HomeView& out) {
  if (!model || !in.deck.linked) {
    const bool had = (out.link == HomeLink::Live || out.link == HomeLink::Lost) && out.hasHero;
    if (had && !in.radioOff) {
      // The agents shown last stay; their figures are no longer trusted.
      out.link = HomeLink::Lost;
      for (int w = 0; w < 2; ++w) {
        if (out.usage[w].state != DockState::None) out.usage[w] = UsageRow{DockState::Unknown};
        memset(out.usageFigure[w], 0, sizeof(out.usageFigure[w]));
      }
    } else {
      memset(static_cast<void*>(&out), 0, sizeof(out));
      out.link = in.radioOff ? HomeLink::Off : HomeLink::Never;
      out.mood = Mood::Asleep;
    }
    fillFixed(out, in);
    return;
  }
  // Every byte known, so allHash() can hash the struct whole.
  memset(static_cast<void*>(&out), 0, sizeof(out));
  fillFixed(out, in);
  out.link = HomeLink::Live;
  out.linkMark = in.deck.linkMark;
  out.mood = moodOf(*model);
  copy(out.host, sizeof(out.host), in.deck.host);

  uint8_t order[agentlink::MAX_SESSIONS];
  const size_t n = model->ordered(order, agentlink::MAX_SESSIONS);
  const Session* first = nullptr;
  for (size_t i = 0; i < n; ++i) {
    const Session& s = model->session(order[i]);
    if (s.state == AL_SESS_STATE_ENDED) continue;
    if (!first) first = &s;
    const Attention* att = model->attentionForSession(s.sid);
    const int t =
        tallyOf(sessionLook(agentlink::shownState(s), att != nullptr, att && att->kind == AL_ATT_KIND_QUESTION));
    if (t >= 0 && out.tallies[t] < 99) ++out.tallies[t];
  }
  for (size_t i = 0; i < model->attentionCount() && out.ridCount < agentlink::MAX_ATTENTIONS; ++i) {
    out.rids[out.ridCount++] = model->attention(i).rid;
  }
  out.waitCount = static_cast<uint8_t>(model->waitingCount() > 255 ? 255 : model->waitingCount());
  for (int w = 0; w < 2; ++w) {
    UsageRow& r = out.usage[w];
    r = in.deck.usage ? usageRow(*in.deck.usage, w == 0 ? UsageWindow::FiveHour : UsageWindow::Week, in.deck.nowUnix)
                      : UsageRow{};
    if (r.state == DockState::Resets || r.state == DockState::RunsOut) {
      snprintf(out.usageFigure[w], sizeof(out.usageFigure[w]), "%u%%", static_cast<unsigned>(r.pct));
    }
  }
  if (!first) return;
  out.hasHero = true;
  buildHero(out.hero, *first, model->attentionForSession(first->sid), in.deck);
  out.heroWaits = out.hero.look == Look::NeedsYou || out.hero.look == Look::Asks;
}

// ---- Hashes

uint32_t urgentHash(const HomeView& v) {
  agentlink::Fnv h;
  h.byte(v.hasHero ? 1 : 0);
  h.byte(v.hasHero && v.link == HomeLink::Lost ? 1 : 0);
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
  h.add(static_cast<uint32_t>(v.waitCount));
  h.add(v.heroWaits ? v.hero.sid : 0u);
  return h.value();
}

uint32_t allHash(const HomeView& v) {
  // Every byte up to the pet: his stage and touches never ask for a paint.
  agentlink::Fnv h;
  h.add(&v, offsetof(HomeView, pet));
  return h.value();
}

// ---- Layout

void layoutHome(const Box& area, const HomeView& view, HomeLayout& out) {
  out = HomeLayout{};
  // One mark: the Legend, so what each mark means is a tap away from Home (the user test).
  layoutRail(area, 1, out.rail);
  // Home is where back ends: no back mark, the title starts at the edge.
  out.rail.title = Box{out.rail.rail.x + PAD, out.rail.rail.y, out.rail.title.right() - out.rail.rail.x - PAD, RAIL_H};
  out.rail.back = Box{};

  Box rest = area;
  rest.cutTop(RAIL_H);
  rest.cutTop(HOME_GAP);
  out.dock = rest.cutBottom(HOME_DOCK_H);
  rest.cutBottom(HOME_GAP);
  out.folded = !view.hasHero;
  out.agents = rest.cutTop(out.folded ? HOME_AGENTS_FOLDED_H : HOME_AGENTS_H);
  rest.cutTop(HOME_GAP);
  out.book = rest;

  // The agents' card.
  Box inner = out.agents.inset(W_RULE);
  out.head = inner.cutTop(HOME_HEAD_H);
  if (!out.folded) {
    out.hero = inner;
    out.heroHead = inner.cutTop(HERO_HEAD_H);
    out.heroBody = inner;
    out.heroBody.cutBottom(W_HEAVY);  // clear of the heavy frame
    out.heroOpens = view.link == HomeLink::Live;
  }
  Box head = out.head.inset(GAP, 0);
  out.blot = Box{head.x, head.y + (head.h - BLOT) / 2, BLOT, BLOT};
  head.cutLeft(BLOT + PAD);
  head.cutRight(PAD - GAP);
  Box top = head.cutTop(head.h / 2);
  out.open = top.cutRight(28);
  top.cutRight(GAP);
  out.status = top;
  const int half = (head.w - PAD) / 2;
  out.usage[0] = Box{head.x, head.y, half, head.h};
  out.usage[1] = Box{head.right() - half, head.y, half, head.h};

  // The books' card: the book being read on top, the books read before in the room that is left.
  Box book = out.book;
  out.current = book.cutTop(HOME_BOOK_H);
  const Box cur = out.current.inset(PAD + 4, 0);
  out.cover = Box{cur.x, cur.y + (cur.h - HOME_COVER_H) / 2, HOME_COVER_W, HOME_COVER_H};
  const int tx = out.cover.right() + PAD + 4;
  Box text{tx, out.cover.y, cur.right() - tx, out.cover.h};
  out.progress = text.cutBottom(BAR_BOX_H + GAP);
  out.title = text;
  const int more = view.shelf.count > 1 ? view.shelf.count - 1 : 0;
  int rows = book.h / HOME_RECENT_H;
  if (rows > HOME_RECENTS) rows = HOME_RECENTS;
  if (rows > more) rows = more;
  for (int i = 0; i < rows; ++i) out.recents[i] = book.cutTop(HOME_RECENT_H);
  out.recentCount = static_cast<uint8_t>(rows);

  // The dock: equal buttons, the last one to the edge.
  const int n = view.dockCount > HOME_DOCK_MAX ? HOME_DOCK_MAX : view.dockCount;
  out.dockCount = static_cast<uint8_t>(n);
  if (n > 0) {
    const int w = (out.dock.w - (n - 1) * GAP) / n;
    const int h = out.dock.h - GAP;
    for (int i = 0; i < n; ++i) {
      const int x = out.dock.x + i * (w + GAP);
      out.dockCells[i] = Box{x, out.dock.y + GAP / 2, i == n - 1 ? out.dock.right() - x : w, h};
    }
  }
}

HomeHit hitHome(const HomeLayout& l, const int x, const int y, int* index) {
  if (l.rail.marks[0].contains(x, y)) return HomeHit::Legend;
  if (l.heroOpens && l.hero.contains(x, y)) return HomeHit::Hero;
  if (l.agents.contains(x, y)) return HomeHit::Deck;
  if (l.current.contains(x, y)) return HomeHit::Book;
  for (int i = 0; i < l.recentCount; ++i) {
    if (l.recents[i].contains(x, y)) {
      if (index) *index = i;
      return HomeHit::Recent;
    }
  }
  for (int i = 0; i < l.dockCount; ++i) {
    if (l.dockCells[i].contains(x, y)) {
      if (index) *index = i;
      return HomeHit::Dock;
    }
  }
  return HomeHit::None;
}

// ---- Draw

namespace {

// One line of `text` cut to the box's width, vertically centred. Returns the width drawn.
int textMid(Canvas& c, const Font f, const Box& box, const char* text, const Cut cut = Cut::End) {
  if (!text || !*text || box.w <= 0) return 0;
  char buf[96];
  const size_t n = fitText(c, f, text, strlen(text), box.w, cut, buf, sizeof(buf));
  if (n == 0) return 0;
  c.text(f, box.x, box.y + (box.h - lineH(f)) / 2, buf, n);
  return c.textWidth(f, buf, n);
}

void glyphMid(Canvas& c, const ag::Glyph& g, const int x, const Box& row) {
  c.glyph(g, x, row.y + (row.h - g.size) / 2);
}

void glyphCentred(Canvas& c, const ag::Glyph& g, const Box& box) {
  c.glyph(g, box.x + (box.w - g.size) / 2, box.y + (box.h - g.size) / 2);
}

// `text` wrapped into the top of `box`, at most `maxLines` lines, the last one cut with an ellipsis
// when more follows. Returns the height used.
int wrapped(Canvas& c, const Font f, const Box& box, const char* text, const int maxLines) {
  if (!text || !*text || maxLines <= 0 || box.w <= 0) return 0;
  constexpr int CAP = 5;
  LineSpan spans[CAP];
  const size_t len = strlen(text);
  const int cap = maxLines + 1 < CAP ? maxLines + 1 : CAP;
  const WrapResult r = wrapText(c, f, text, len, box.w, Wrap::Prose, spans, cap);
  const int lines = static_cast<int>(r.count) < maxLines ? static_cast<int>(r.count) : maxLines;
  const bool more = static_cast<int>(r.count) > maxLines || r.truncated;
  const int lh = lineH(f);
  for (int i = 0; i < lines; ++i) {
    const LineSpan& s = spans[i];
    const int y = box.y + i * lh;
    if (i == lines - 1 && more) {
      // The rest of the text from here, cut at the end to the line.
      char buf[96];
      const size_t n = fitText(c, f, text + s.off, len - s.off, box.w, Cut::End, buf, sizeof(buf));
      if (n) c.text(f, box.x, y, buf, n);
    } else if (s.len > 0) {
      c.text(f, box.x, y, text + s.off, s.len);
    }
  }
  return lines * lh;
}

const ag::Glyph& linkGlyph(const HomeView& v) {
  if (v.link == HomeLink::Off) return ag::bt_off28;
  if (v.link != HomeLink::Live) return ag::monitor_off28;
  return v.linkMark == LinkMark::Ble ? ag::bt28 : ag::plug28;
}

// The mood without Blot: the state's own mark.
const ag::Glyph& moodGlyph(const Mood mood) {
  switch (mood) {
    case Mood::Alert:
      return ag::wait52;
    case Mood::Sad:
      return ag::error52;
    case Mood::Busy:
      return ag::work52;
    case Mood::Happy:
      return ag::done52;
    default:
      return ag::idle52;
  }
}

const ag::Glyph& dockGlyph(const HomeDock item) {
  switch (item) {
    case HomeDock::Files:
      return ag::folder36;
    case HomeDock::Plugins:
      return ag::puzzle36;
    case HomeDock::Catalog:
      return ag::web36;
    case HomeDock::Transfer:
      return ag::transfer36;
    case HomeDock::Settings:
      return ag::gear36;
    default:
      return ag::library36;
  }
}

// The counts by state, each in its own place: a count of none draws nothing.
void drawTallies(Canvas& c, const Box& row, const HomeView& v) {
  const int cell = row.w / HOME_TALLIES;
  for (int i = 0; i < HOME_TALLIES; ++i) {
    if (v.tallies[i] == 0) continue;
    const Box b{row.x + i * cell, row.y, cell, row.h};
    const ag::Glyph& g = lookGlyph<28>(TALLY_LOOK[i]);
    glyphMid(c, g, b.x, b);
    char fig[4];
    snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(v.tallies[i]));
    textMid(c, Font::LabelBold, Box{b.x + g.size + 6, b.y, b.w - g.size - 6, b.h}, fig);
  }
}

// One usage window in the head: its label, a short bar with the pace tick, the figure.
void drawUsage(Canvas& c, const Box& box, const UsageRow& r, const char* label, const char* figure) {
  if (r.state == DockState::None) return;
  Box row = box;
  textMid(c, Font::Tiny, row.cutLeft(22), label);
  row.cutLeft(4);
  const Box fig = row.cutRight(46);
  row.cutRight(6);
  BarSpec spec;
  if (r.state != DockState::Unknown) {
    spec.fill = r.fill;
    spec.pace = r.pace;
    if (r.state == DockState::RunsOut) spec.tail = 1000;
    textMid(c, Font::Code, fig, figure);
  }
  drawBar(c, Box{row.x, row.y + (row.h - BAR_BOX_H) / 2 - BAR_TICK_H / 2, row.w, BAR_BOX_H}, spec);
}

void drawAgents(Canvas& c, const HomeLayout& l, const HomeView& v) {
  const bool live = v.link == HomeLink::Live;
  // The frame says whether something waits. No corner tab here: Blot's face carries the "!".
  c.roundFrame(l.agents, R_CARD, live && v.heroWaits ? W_HEAVY : W_RULE);
  if (v.blot) {
    v2::drawPet(c, l.blot, petMood(v.mood, v.pet), v.pet.stage, petWaking(v.mood, v.pet));
  } else {
    glyphCentred(c, moodGlyph(v.mood), l.blot);
  }
  glyphCentred(c, ag::next28, l.open);
  switch (v.link) {
    case HomeLink::Off:
      glyphMid(c, ag::bt_off28, l.status.x, l.status);
      break;
    case HomeLink::Never: {
      glyphMid(c, ag::monitor_off28, l.status.x, l.status);
      Box t = l.status;
      t.cutLeft(28 + GAP);
      textMid(c, Font::Label, t, v.searching);
      break;
    }
    default:
      drawTallies(c, l.status, v);
      break;
  }
  for (int w = 0; w < 2; ++w) drawUsage(c, l.usage[w], v.usage[w], v.windowLabel[w], v.usageFigure[w]);
  if (l.folded) return;
  c.fill(Box{l.head.x + PAD, l.head.bottom() - W_HAIR / 2, l.head.w - 2 * PAD, W_HAIR});
  drawHero(c, l.heroHead, l.heroBody, v.hero, false, false);
}

void drawProgress(Canvas& c, const Box& box, const int8_t progress) {
  if (progress < 0) return;
  Box row = box;
  char fig[6];
  snprintf(fig, sizeof(fig), "%d%%", progress > 100 ? 100 : progress);
  const int fw = c.textWidth(Font::LabelBold, fig, strlen(fig));
  textMid(c, Font::LabelBold, row.cutRight(fw), fig);
  row.cutRight(GAP);
  const int fill = (progress > 100 ? 100 : progress) * 10;
  drawBar(c, Box{row.x, row.y + (row.h - BAR_BOX_H) / 2 - BAR_TICK_H / 2, row.w, BAR_BOX_H},
          BarSpec{static_cast<int16_t>(fill), -1, -1});
}

void drawBooks(Canvas& c, const HomeLayout& l, const HomeView& v) {
  drawCard(c, l.book, CardStyle::Plain);
  const HomeShelf& shelf = v.shelf;
  if (shelf.count == 0) {
    // No book yet: the open book, and where to find one.
    const ag::Glyph& g = ag::read96;
    const int textH = v.noBook ? GAP + lineH(Font::Label) : 0;
    const Box gb = l.current.centred(g.size, g.size + textH);
    c.glyph(g, gb.x, gb.y);
    if (v.noBook && *v.noBook) {
      char buf[64];
      const size_t n =
          fitText(c, Font::Label, v.noBook, strlen(v.noBook), l.current.w - 2 * PAD, Cut::End, buf, sizeof(buf));
      const int w = c.textWidth(Font::Label, buf, n);
      c.text(Font::Label, l.current.x + (l.current.w - w) / 2, gb.y + g.size + GAP, buf, n);
    }
    return;
  }
  const HomeBook& b = shelf.books[0];
  if (!shelf.cover) drawHomeCoverBlank(c, l.cover);
  Box text = l.title;
  const int used = wrapped(c, Font::BodyBold, text, b.title, 3);
  text.cutTop(used + GAP / 2);
  if (b.author[0] && text.h >= lineH(Font::Label)) {
    textMid(c, Font::Label, Box{text.x, text.y, text.w, lineH(Font::Label)}, b.author);
  }
  drawProgress(c, l.progress, b.progress);

  for (int i = 0; i < l.recentCount; ++i) {
    const HomeBook& r = shelf.books[1 + i];
    const Box& rb = l.recents[i];
    c.fill(Box{rb.x + PAD, rb.y, rb.w - 2 * PAD, W_HAIR});
    Box row = rb.inset(PAD + 4, 0);
    const Box g = row.cutLeft(28);
    glyphCentred(c, ag::read28, g);
    row.cutLeft(PAD);
    if (r.progress >= 0) {
      const int w = drawCtxBar(c, row, static_cast<uint8_t>(r.progress > 100 ? 100 : r.progress), 48);
      row.cutRight(w + PAD);
    }
    if (r.author[0]) {
      Box top = row.cutTop(row.h / 2);
      top.cutTop(6);
      row.cutBottom(6);
      textMid(c, Font::LabelBold, top, r.title);
      textMid(c, Font::Label, row, r.author);
    } else {
      textMid(c, Font::LabelBold, row, r.title);
    }
  }
}

}  // namespace

void drawHomeCoverBlank(Canvas& c, const Box& cover) {
  c.frame(cover, W_HAIR);
  glyphCentred(c, ag::read36, cover);
}

void drawHome(Canvas& c, const HomeLayout& l, const HomeView& v) {
  RailView rail;
  rail.back = false;
  rail.titleGlyph = &linkGlyph(v);
  rail.title = v.host[0] ? v.host : nullptr;
  rail.titleFont = Font::Label;
  rail.battery = v.battery;
  rail.marks[0] = &ag::legend28;
  rail.markCount = 1;
  drawRail(c, l.rail, rail);
  if (v.link == HomeLink::Lost) {
    const Box& r = l.rail.rail;
    drawHatch(c, Box{r.x, r.bottom() - DECK_LOST_BAND_H, r.w, DECK_LOST_BAND_H});
  }
  drawAgents(c, l, v);
  drawBooks(c, l, v);
  for (int i = 0; i < l.dockCount; ++i) {
    // The mark the front keys chose carries the heavier frame; nothing is filled.
    drawButton(c, l.dockCells[i], i == v.dockSel ? ButtonStyle::Outline : ButtonStyle::Quiet, &dockGlyph(v.dock[i]));
  }
}

}  // namespace agentui
