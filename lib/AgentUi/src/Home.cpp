#include "AgentUi/Home.h"

#include <AgentLink/Repaint.h>

#include <cstddef>
#include <cstring>

#include "AgentUi/Text.h"

namespace agentui {

namespace {

namespace ag = agentglyph;
using agentlink::Attention;
using agentlink::Session;
using v2::Glyph;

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
  out.pair = in.pair;
  out.radioOff = in.radioOffWord;
  out.noBook = in.noBook;
}

State stateOfSession(const Session& s, const Attention* att) {
  return stateOf(sessionLook(agentlink::shownState(s), att != nullptr, att && att->kind == AL_ATT_KIND_QUESTION));
}

// The lead's line: what it asks, else what its turn is about, else how it ended. An idle agent has
// none (C5).
void fillLead(HomeLead& out, const Session& s, const Attention* att, const DeckInputs& in) {
  const bool meta = in.privacy == AL_PRIVACY_META;
  out.sid = s.sid;
  out.state = stateOfSession(s, att);
  out.kind = HOME_NO_KIND;  // the view was zeroed, and 0 is a kind
  copy(out.name, sizeof(out.name), s.repo[0] ? s.repo : "?");
  const char* title = nullptr;
  if (att) {
    out.rid = att->rid;
    if (att->kind == AL_ATT_KIND_QUESTION) {
      out.kind = KIND_ASK;
      title = att->questionCount > 0 ? att->questions[0].text : att->text;
    } else {
      out.kind = toolKind(s.tool, att->text);
      title = att->title[0] ? att->title : att->text;
    }
  } else if (s.agent == AL_AGENT_SHELL) {
    out.kind = KIND_SHELL;
    title = s.sum;
  } else {
    switch (agentlink::shownState(s)) {
      case AL_SESS_STATE_WORK:
      case AL_SESS_STATE_START:
        title = s.sum;
        break;
      case AL_SESS_STATE_DONE:
        title = s.lp[0] ? s.lp : s.sum;
        break;
      case AL_SESS_STATE_ERROR:
        title = s.er[0] ? s.er : (s.sum[0] ? s.sum : s.lp);
        break;
      default:
        break;
    }
  }
  if (!meta) copy(out.title, sizeof(out.title), title);
}

}  // namespace

// ---- Build

void buildHomeView(const agentlink::Model* model, const HomeInputs& in, HomeView& out) {
  if (!model || !in.deck.linked) {
    const bool had = (out.link == HomeLink::Live || out.link == HomeLink::Lost) && out.hasLead;
    if (had && !in.radioOff) {
      // The agents shown last stay, under the lost band.
      out.link = HomeLink::Lost;
    } else {
      memset(static_cast<void*>(&out), 0, sizeof(out));
      out.link = in.radioOff ? HomeLink::Off : (in.paired ? HomeLink::Absent : HomeLink::Never);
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

  // The Deck's order: the first live session leads, the others are pips.
  uint8_t order[agentlink::MAX_SESSIONS];
  const size_t n = model->ordered(order, agentlink::MAX_SESSIONS);
  for (size_t i = 0; i < n; ++i) {
    const Session& s = model->session(order[i]);
    if (s.state == AL_SESS_STATE_ENDED) continue;
    const Attention* att = model->attentionForSession(s.sid);
    if (!out.hasLead) {
      out.hasLead = true;
      fillLead(out.lead, s, att, in.deck);
    } else if (out.pipCount < HOME_PIPS_MAX) {
      out.pips[out.pipCount++] = stateOfSession(s, att);
    }
  }
}

// ---- Hashes

uint32_t urgentHash(const HomeView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.link));
  h.byte(v.hasLead ? 1 : 0);
  if (v.hasLead) {
    h.add(v.lead.sid);
    h.add(v.lead.rid);
    h.byte(static_cast<uint8_t>(v.lead.state));
    h.add(v.lead.title);
  }
  h.byte(v.pipCount);
  for (int i = 0; i < v.pipCount; ++i) h.byte(static_cast<uint8_t>(v.pips[i]));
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
  using namespace v2;
  out = HomeLayout{};
  const Box col = column(area);
  const int top = area.y;

  // Home is where back ends: no back; the link in the glyph column; one mark, the Legend.
  HeadSpec head;
  head.back = false;
  head.marks = 1;
  layoutHead(area, head, out.head);
  out.band = lostBand(out.head);

  out.agents = Box{col.x, top + HOME_AGENTS_Y, col.w, HOME_AGENTS_H};
  out.pet = petBox(Box{col.x, top + HOME_PET_Y, PET, PET});
  out.petHit = Box{col.x, out.agents.y, INDENT_PET, out.agents.h};
  const int tx = col.x + INDENT_PET;
  const int tw = col.right() - tx;
  out.lead = Box{tx, out.agents.y, tw, HOME_LEAD_H};
  out.name = Box{tx, top + HOME_NAME_Y, tw, PITCH_READ};
  for (int i = 0; i < HOME_TITLE_LINES; ++i) {
    out.title[i] = Box{tx, top + HOME_TITLE_Y + i * PITCH_LABEL, tw, PITCH_LABEL};
  }
  out.pipsHit = Box{tx, out.lead.bottom(), tw, out.agents.bottom() - out.lead.bottom()};
  out.pips = Box{tx, top + HOME_PIPS_Y, tw, v2::PIP};
  out.rules[0] = ruleAt(area, top + HOME_RULE1_Y);
  out.rules[1] = ruleAt(area, top + HOME_RULE2_Y);

  out.book = Box{col.x, top + HOME_BOOK_Y, col.w, HOME_BOOK_H};
  out.cover = Box{col.x, out.book.y, HOME_COVER_W, HOME_COVER_H};
  const int bx = col.x + INDENT_COVER;
  const int bw = col.right() - bx;
  out.bookTitle = Box{bx, out.book.y, bw, 2 * PITCH_READ};
  out.author = Box{bx, out.bookTitle.bottom() + v2::GAP, bw, PITCH_LABEL};
  out.gauge = Box{bx, out.book.bottom() - GAUGE_H, bw, GAUGE_H};

  out.recent = Box{col.x, top + HOME_RECENT_Y, col.w, HOME_RECENTS * HOME_RECENT_H};
  for (int i = 0; i < HOME_RECENTS; ++i) {
    out.recents[i] = Box{col.x, out.recent.y + i * HOME_RECENT_H, col.w, HOME_RECENT_H};
  }
  const int more = view.shelf.count > 1 ? view.shelf.count - 1 : 0;
  out.recentCount = static_cast<uint8_t>(more > HOME_RECENTS ? HOME_RECENTS : more);

  layoutDock(area, view.dockCount, out.dock);
  out.leadOpens =
      view.link == HomeLink::Live && view.hasLead && (view.lead.state == State::Wait || view.lead.state == State::Work);
}

HomeHit hitHome(const HomeLayout& l, const int x, const int y, int* index) {
  if (l.head.marks[0].contains(x, y)) return HomeHit::Legend;
  if (l.petHit.contains(x, y) || l.pipsHit.contains(x, y)) return HomeHit::Deck;
  if (l.lead.contains(x, y)) return l.leadOpens ? HomeHit::Lead : HomeHit::Deck;
  if (l.book.contains(x, y)) return HomeHit::Book;
  for (int i = 0; i < l.recentCount; ++i) {
    if (l.recents[i].contains(x, y)) {
      if (index) *index = i;
      return HomeHit::Recent;
    }
  }
  const int d = v2::dockHit(l.dock, x, y);
  if (d >= 0) {
    if (index) *index = d;
    return HomeHit::Dock;
  }
  return HomeHit::None;
}

// ---- Draw

namespace {

void glyphCentred(Canvas& c, const Glyph& g, const Box& box) {
  c.glyph(g, box.x + (box.w - g.size) / 2, box.y + (box.h - g.size) / 2);
}

// One line of `text` at the left of `box`, vertically centred, cut at the end to its width.
void textLeft(Canvas& c, const Font f, const Box& box, const char* text) {
  if (!text || !*text || box.w <= 0) return;
  char buf[96];
  const size_t n = fitText(c, f, text, strlen(text), box.w, Cut::End, buf, sizeof(buf));
  if (n > 0) c.text(f, box.x, box.y + (box.h - c.lineHeight(f)) / 2, buf, n);
}

// `text` on the lines `lines` (each a box of one line), the first starting `indent` further right;
// every line wraps at the first line's width. The last line is cut with an ellipsis when more follows.
void lines(Canvas& c, const Font f, const Box* boxes, const int count, const int indent, const char* text) {
  if (!text || !*text || count <= 0) return;
  constexpr int CAP = 4;
  LineSpan spans[CAP];
  const size_t len = strlen(text);
  const int width = boxes[0].w - indent;
  if (width <= 0) return;
  const int cap = count + 1 < CAP ? count + 1 : CAP;
  const WrapResult r = wrapText(c, f, text, len, width, Wrap::Prose, spans, cap);
  const int n = static_cast<int>(r.count) < count ? static_cast<int>(r.count) : count;
  const bool more = static_cast<int>(r.count) > count || r.truncated;
  for (int i = 0; i < n; ++i) {
    const LineSpan& s = spans[i];
    const Box line{boxes[i].x + (i == 0 ? indent : 0), boxes[i].y, width, boxes[i].h};
    const int y = line.y + (line.h - c.lineHeight(f)) / 2;
    if (i == n - 1 && more) {
      char buf[96];
      const size_t k = fitText(c, f, text + s.off, len - s.off, width, Cut::End, buf, sizeof(buf));
      if (k > 0) c.text(f, line.x, y, buf, k);
    } else if (s.len > 0) {
      c.text(f, line.x, y, text + s.off, s.len);
    }
  }
}

const Glyph* linkGlyph(const HomeView& v) {
  switch (v.link) {
    case HomeLink::Live:
      return v.linkMark == LinkMark::Ble ? &ag::bt24 : &ag::plug24;
    case HomeLink::Lost:
      // The link struck.
      return v.linkMark == LinkMark::Ble ? &ag::bt_off24 : &ag::monitor_off24;
    default:
      // The agents zone says why there is no link: said once (C3).
      return nullptr;
  }
}

const Glyph& dockGlyph(const HomeDock item) {
  switch (item) {
    case HomeDock::Files:
      return ag::folder32;
    case HomeDock::Plugins:
      return ag::puzzle32;
    case HomeDock::Catalog:
      return ag::web32;
    case HomeDock::Transfer:
      return ag::transfer32;
    case HomeDock::Settings:
      return ag::gear32;
    default:
      return ag::library32;
  }
}

void drawAgents(Canvas& c, const HomeLayout& l, const HomeView& v) {
  if (v.blot) {
    v2::drawPet(c, l.pet, petMood(v.mood, v.pet), v.pet.stage, petWaking(v.mood, v.pet));
  } else if (v.hasLead) {
    glyphCentred(c, stateGlyph<48>(v.lead.state), l.pet);
  }
  if (!v.hasLead) {
    // An empty state: one 48 px glyph and one Label line beside him. Linked with no agent: nothing.
    const Glyph* g = nullptr;
    const char* word = nullptr;
    switch (v.link) {
      case HomeLink::Off:
        g = &ag::bt_off48;
        word = v.radioOff;
        break;
      case HomeLink::Never:
        g = &ag::bt48;
        word = v.pair;
        break;
      case HomeLink::Absent:
        g = &ag::monitor_off48;
        word = v.searching;
        break;
      default:
        break;
    }
    if (g) {
      c.glyph(*g, l.name.x, l.name.y);
      textLeft(c, Font::Label, Box{l.name.x, l.name.y + g->size + v2::GAP, l.name.w, v2::PITCH_LABEL}, word);
    }
    return;
  }
  textLeft(c, Font::ReadBold, l.name, v.lead.name);
  int indent = 0;
  if (v.lead.kind != HOME_NO_KIND) {
    const Glyph& k = kindGlyph<24>(v.lead.kind);
    c.glyph(k, l.title[0].x, l.title[0].y + (l.title[0].h - k.size) / 2);
    indent = k.size + v2::GAP;
  }
  lines(c, Font::Label, l.title, HOME_TITLE_LINES, indent, v.lead.title);
  if (v.pipCount > 0) {
    const Glyph* pips[HOME_PIPS_MAX];
    const int n = v.pipCount < HOME_PIPS_MAX ? v.pipCount : HOME_PIPS_MAX;
    for (int i = 0; i < n; ++i) pips[i] = &stateGlyph<16>(v.pips[i]);
    v2::drawPips(c, l.pips, pips, v.pipCount);
  }
}

void drawBook(Canvas& c, const HomeLayout& l, const HomeView& v) {
  const HomeShelf& shelf = v.shelf;
  if (shelf.count == 0) {
    // No book yet: the open book in the glyph column, and where to find one.
    const Box row{l.book.x, l.book.y, v2::GLYPH_COL, v2::ROW1_H};
    glyphCentred(c, ag::book32, row);
    textLeft(c, Font::Label, Box{l.book.x + v2::INDENT_GLYPH, l.book.y, l.book.w - v2::INDENT_GLYPH, v2::ROW1_H},
             v.noBook);
    return;
  }
  const HomeBook& b = shelf.books[0];
  if (!shelf.cover) drawHomeCoverBlank(c, l.cover);
  const Box titleLines[2] = {Box{l.bookTitle.x, l.bookTitle.y, l.bookTitle.w, v2::PITCH_READ},
                             Box{l.bookTitle.x, l.bookTitle.y + v2::PITCH_READ, l.bookTitle.w, v2::PITCH_READ}};
  lines(c, Font::Read, titleLines, 2, 0, b.title);
  textLeft(c, Font::Label, l.author, b.author);
  if (b.progress >= 0) {
    // How far, as one gauge across the text column: no figure.
    v2::GaugeLayout g;
    g.gauge = l.gauge;
    g.track = l.gauge;
    v2::GaugeView gv;
    gv.fill = static_cast<int16_t>((b.progress > 100 ? 100 : b.progress) * 10);
    v2::drawGauge(c, g, gv);
  }
}

}  // namespace

void drawHomeCoverBlank(Canvas& c, const Box& cover) {
  c.frame(cover, v2::W_LINE);
  glyphCentred(c, ag::book32, cover);
}

void drawHome(Canvas& c, const HomeLayout& l, const HomeView& v) {
  v2::HeadView head;
  head.glyph = linkGlyph(v);
  head.marks[0] = &ag::legend24;
  head.battery = v.battery;
  v2::drawHead(c, l.head, head);
  if (v.link == HomeLink::Lost) v2::drawLostBand(c, l.band);
  drawAgents(c, l, v);
  v2::drawRule(c, l.rules[0]);
  drawBook(c, l, v);
  v2::drawRule(c, l.rules[1]);
  for (int i = 0; i < l.recentCount; ++i) textLeft(c, Font::Label, l.recents[i], v.shelf.books[1 + i].title);
  const Glyph* dock[HOME_DOCK_MAX] = {};
  for (int i = 0; i < l.dock.count; ++i) dock[i] = &dockGlyph(v.dock[i]);
  v2::drawDock(c, l.dock, dock, v.dockSel);
}

}  // namespace agentui
