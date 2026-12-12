#include "AgentUi/Colophon.h"

#include <cstdio>
#include <cstring>

#include "AgentUi/Format.h"
#include "AgentUi/Kinds.h"
#include "AgentUi/Parts.h"
#include "AgentUi/Tokens.h"

namespace agentui {

namespace ag = agentglyph;

// ---- Blot II

uint8_t petStage(const uint16_t ageDays) { return ageDays < PET_STAGE2_DAYS ? 1 : ageDays < PET_STAGE3_DAYS ? 2 : 3; }

const ag::Glyph& petBody(const uint8_t stage) {
  switch (stage) {
    case 1:
      return ag::pet_body1_96;
    case 3:
      return ag::pet_body3_96;
    default:
      return ag::pet_body2_96;
  }
}

const ag::Glyph& petFace(const Mood mood, const bool waking) {
  if (waking) return ag::pet_waking48;
  switch (mood) {
    case Mood::Happy:
      return ag::pet_happy48;
    case Mood::Busy:
      return ag::pet_busy48;
    case Mood::Alert:
      return ag::pet_alert48;
    case Mood::Sad:
      return ag::pet_sad48;
    default:
      return ag::pet_asleep48;
  }
}

const ag::Glyph* petMark(const Mood mood) {
  switch (mood) {
    case Mood::Happy:
      return &stateGlyph<24>(State::Done);
    case Mood::Busy:
      return &stateGlyph<24>(State::Work);
    case Mood::Alert:
      return &stateGlyph<24>(State::Wait);
    case Mood::Sad:
      return &stateGlyph<24>(State::Error);
    default:
      return nullptr;
  }
}

namespace {
bool pressing(const Mood mood) { return mood == Mood::Alert || mood == Mood::Sad; }
}  // namespace

Mood petMood(const Mood mood, const PetTouch& touch) { return touch.thanks && !pressing(mood) ? Mood::Happy : mood; }

bool petWaking(const Mood mood, const PetTouch& touch) { return touch.waking && !pressing(mood); }

Mood moodOf(const agentlink::Model& model) {
  if (model.waitingCount() > 0) return Mood::Alert;
  bool failed = false, working = false, done = false;
  for (size_t i = 0; i < model.sessionCount(); ++i) {
    switch (model.session(i).state) {
      case AL_SESS_STATE_INPUT:
        // Waiting on its terminal; with its last request answered here the input is stale: busy.
        if (agentlink::waitsOnPc(model.session(i), model.attentionForSession(model.session(i).sid) != nullptr)) {
          return Mood::Alert;
        }
        working = true;
        break;
      case AL_SESS_STATE_ERROR:
        failed = true;
        break;
      case AL_SESS_STATE_WORK:
        working = true;
        break;
      case AL_SESS_STATE_DONE:
        done = true;
        break;
      default:
        break;
    }
  }
  return failed ? Mood::Sad : working ? Mood::Busy : done ? Mood::Happy : Mood::Asleep;
}

// ---- The ledger

namespace {

constexpr uint32_t DAY_S = 86400;
constexpr uint32_t ALL_DAYS = 0xFFFFFFFFu;

uint32_t localSeconds(const uint32_t unixSeconds, const int offsetMinutes) {
  const int64_t t = static_cast<int64_t>(unixSeconds) + static_cast<int64_t>(offsetMinutes) * 60;
  return t < 0 ? 0 : static_cast<uint32_t>(t);
}

// One finish: the session and the second it finished. Never 0, which marks an empty slot.
uint32_t finishKey(const agentlink::Session& s) {
  const uint32_t k = (s.sid * 2654435761u) ^ (s.tst * 40503u) ^ (s.state == AL_SESS_STATE_ERROR ? 0x9E3779B9u : 0);
  return k ? k : 1;
}

void bumpNibble(uint8_t& cell, const bool high) {
  const uint8_t n = high ? cell >> 4 : cell & 0x0F;
  if (n == 0x0F) return;
  cell = static_cast<uint8_t>(high ? (cell & 0x0F) | ((n + 1) << 4) : (cell & 0xF0) | (n + 1));
}

template <typename T>
void addSat(T& sum, const uint32_t n) {
  const T max = static_cast<T>(~static_cast<T>(0));
  sum = n > static_cast<uint32_t>(max - sum) ? max : static_cast<T>(sum + n);
}

}  // namespace

uint32_t localDay(const uint32_t unixSeconds, const int offsetMinutes) {
  return unixSeconds ? localSeconds(unixSeconds, offsetMinutes) / DAY_S : 0;
}

bool ledgerRoll(DayLedger& l, const uint32_t nowUnix, const int offsetMinutes) {
  const uint32_t today = localDay(nowUnix, offsetMinutes);
  if (today == 0 || today <= l.day) return false;
  const uint32_t gone = l.day ? today - l.day : 32;
  for (uint32_t i = 0; i < gone && i < 33; ++i) {
    // A run that fills all of `days` keeps its length in `carry` as its oldest day leaves.
    l.carry = l.days == ALL_DAYS ? static_cast<uint16_t>(l.carry < 0xFFFF ? l.carry + 1 : l.carry) : 0;
    l.days <<= 1;
  }
  l.day = today;
  l.figs = 0;
  l.done = l.failed = 0;
  l.files = l.added = l.removed = l.seconds = 0;
  memset(l.hours, 0, sizeof(l.hours));
  // The ring stays: a session still sitting finished from yesterday is not a finish of today. Its
  // figures belong to the day that left.
  l.figured = 0xFFFF;
  return true;
}

namespace {

// `live`: the finishes in the model now, which keep their slots: one that left the ring while its
// session still sat finished would be counted again.
bool note(DayLedger& l, const agentlink::Session& s, const int offsetMinutes, const uint32_t* live,
          const size_t liveCount) {
  if (l.day == 0 || !agentlink::isFinished(s.state) || s.tst == 0) return false;
  const uint32_t sday = localDay(s.tst, offsetMinutes);
  if (sday > l.day) return false;  // ahead of the day the ledger is on: the next roll's
  const uint32_t ago = l.day - sday;
  const uint32_t key = finishKey(s);
  bool changed = false;
  size_t at = LEDGER_RING;
  for (size_t i = 0; i < LEDGER_RING; ++i) {
    if (l.ring[i] == key) at = i;
  }
  if (at == LEDGER_RING) {
    at = l.ringAt % LEDGER_RING;
    for (size_t tries = 0; tries < LEDGER_RING; ++tries) {
      bool kept = false;
      for (size_t i = 0; i < liveCount; ++i) kept |= live[i] == l.ring[at];
      if (!kept) break;
      at = (at + 1) % LEDGER_RING;
    }
    l.ringAt = static_cast<uint8_t>((at + 1) % LEDGER_RING);
    l.ring[at] = key;
    // Figures are summed only for a finish of today.
    l.figured = static_cast<uint16_t>(ago == 0 ? l.figured & ~(1u << at) : l.figured | (1u << at));
    changed = true;
    const bool done = s.state == AL_SESS_STATE_DONE;
    if (ago == 0) {
      const uint32_t hour = (localSeconds(s.tst, offsetMinutes) % DAY_S) / 3600;
      bumpNibble(l.hours[hour], !done);
      addSat(done ? l.done : l.failed, 1);
    }
    if (done && ago < 32) l.days |= 1u << ago;
  }
  if (!(l.figured & (1u << at)) && s.turn.has != 0) {
    l.figured = static_cast<uint16_t>(l.figured | (1u << at));
    l.figs |= s.turn.has;
    if (s.turn.has & agentlink::TURN_FC) addSat(l.files, s.turn.fc);
    if (s.turn.has & agentlink::TURN_LA) addSat(l.added, s.turn.la);
    if (s.turn.has & agentlink::TURN_LR) addSat(l.removed, s.turn.lr);
    if (s.turn.has & agentlink::TURN_DUR) addSat(l.seconds, s.turn.dur);
    changed = true;
  }
  return changed;
}

}  // namespace

bool ledgerNote(DayLedger& l, const agentlink::Session& s, const int offsetMinutes) {
  return note(l, s, offsetMinutes, nullptr, 0);
}

bool ledgerScan(DayLedger& l, const agentlink::Model& model, const uint32_t nowUnix, const int offsetMinutes) {
  static_assert(LEDGER_RING > agentlink::MAX_SESSIONS, "a slot is always free for a new finish");
  bool changed = ledgerRoll(l, nowUnix, offsetMinutes);
  uint32_t live[agentlink::MAX_SESSIONS];
  size_t n = 0;
  for (size_t i = 0; i < model.sessionCount(); ++i) {
    const agentlink::Session& s = model.session(i);
    if (agentlink::isFinished(s.state) && s.tst) live[n++] = finishKey(s);
  }
  for (size_t i = 0; i < model.sessionCount(); ++i) changed |= note(l, model.session(i), offsetMinutes, live, n);
  return changed;
}

bool ledgerDayCounts(const DayLedger& l) { return l.day != 0 && (l.done > 0 || l.failed > 0 || (l.days & 1)); }

uint32_t ledgerStreak(const DayLedger& l) {
  uint32_t n = 0;
  uint32_t bits = l.days;
  if (!(bits & 1)) bits >>= 1;  // today is not over
  while (bits & 1) {
    ++n;
    bits >>= 1;
  }
  return l.days == ALL_DAYS ? n + l.carry : n;
}

// ---- The Colophon

bool colophonDue(const DayLedger& l, const uint32_t nowUnix, const int offsetMinutes, const bool live) {
  const uint32_t today = localDay(nowUnix, offsetMinutes);
  if (today == 0 || l.day != today) return false;
  return live || l.done > 0 || l.failed > 0;
}

void buildColophon(ColophonView& v, const DayLedger& l, const uint32_t nowUnix, const int offsetMinutes,
                   const uint16_t ageDays) {
  v = ColophonView{};
  v.age = ageDays;
  if (nowUnix) v.minute = static_cast<uint16_t>((localSeconds(nowUnix, offsetMinutes) % DAY_S) / 60);
  memcpy(v.hours, l.hours, sizeof(v.hours));
  v.figs = l.figs;
  v.done = l.done;
  v.failed = l.failed;
  v.files = l.files;
  v.added = l.added;
  v.removed = l.removed;
  v.seconds = l.seconds;
  v.days = static_cast<uint8_t>(l.days & ((1u << COLOPHON_DAYS) - 1));
  v.streak = ledgerStreak(l);
}

namespace {

constexpr int COUNTS_H = PITCH_READ;
constexpr int FIGURES_H = FOOT_H;
constexpr int WEEK_H = FOOT_H;
constexpr int PET_LIFT = 8;     // Blot sits this much above the hub's centre, his age under him
constexpr int COUNT_GAP = 32;   // between the finished and the failed count
constexpr int FIGURE_GAP = 24;  // between the day's tags
constexpr int TODAY_RULE = 6;   // the short rule under today's pip, this far below it

// Sines of 0 to 90 degrees every 7.5, in 1024ths: the 24 spokes sit on the odd steps, the half
// hours of the day's hand on all 48.
constexpr int16_t SIN[13] = {0, 134, 265, 392, 512, 623, 724, 812, 887, 946, 989, 1015, 1024};

int sin48(int k) {
  k %= 48;
  if (k < 0) k += 48;
  if (k > 24) return -sin48(k - 24);
  return SIN[k > 12 ? 24 - k : k];
}

// A point `r` from (cx, cy) at step `k` of 48 round the dial: midnight at the bottom, the morning
// up the left side, noon at the top.
void polar(const int cx, const int cy, const int k, const int r, int& x, int& y) {
  x = cx - r * sin48(k) / 1024;
  y = cy + r * sin48(k + 12) / 1024;
}

void disc(Canvas& c, const int cx, const int cy, const int d, const bool ink = true) {
  c.roundFill(Box{cx - d / 2, cy - d / 2, d, d}, d / 2, ink);
}

void drawDial(Canvas& c, const ColophonLayout& l, const ColophonView& v) {
  const Box& box = l.dial;
  const int cx = box.x + box.w / 2;
  const int cy = box.y + box.h / 2;
  for (int h = 0; h < 24; ++h) {
    const int k = 2 * h + 1;
    const int done = v.hours[h] & 0x0F;
    const int failed = v.hours[h] >> 4;
    int x = 0, y = 0;
    if (done + failed == 0) {
      polar(cx, cy, k, DIAL_SPOKE_R + 2, x, y);
      disc(c, x, y, 4);
      continue;
    }
    const int turns = done + failed > DIAL_SPOKE_TURNS ? DIAL_SPOKE_TURNS : done + failed;
    const int tip = DIAL_SPOKE_R + DIAL_SPOKE_MIN + (turns - 1) * DIAL_SPOKE_STEP;
    // A spoke is a row of discs: the same on any canvas, whatever its lines do with a weight.
    for (int r = DIAL_SPOKE_R; r < tip; r += 3) {
      polar(cx, cy, k, r, x, y);
      disc(c, x, y, 8);
    }
    polar(cx, cy, k, tip, x, y);
    disc(c, x, y, 16);
    if (failed > 0) disc(c, x, y, 8, false);  // an hour with a failed turn ends in a ring
  }
  // The hub, with a tick at midnight, six, noon and eighteen.
  c.roundFrame(Box{cx - DIAL_HUB_R, cy - DIAL_HUB_R, 2 * DIAL_HUB_R, 2 * DIAL_HUB_R}, DIAL_HUB_R, W_LINE);
  c.fill(Box{cx - 1, cy - DIAL_HUB_R, W_LINE, 8});
  c.fill(Box{cx - 1, cy + DIAL_HUB_R - 8, W_LINE, 8});
  c.fill(Box{cx - DIAL_HUB_R, cy - 1, 8, W_LINE});
  c.fill(Box{cx + DIAL_HUB_R - 8, cy - 1, 8, W_LINE});
  // The time the page was made: a bead on the hub.
  if (v.minute != NO_MINUTE) {
    int x = 0, y = 0;
    polar(cx, cy, (v.minute + 15) / 30, DIAL_HUB_R - 1, x, y);
    disc(c, x, y, 18, false);
    disc(c, x, y, 14);
    disc(c, x, y, 6, false);
  }
  // Blot asleep in the hub, his age under him.
  drawPet(c, colophonPet(l), Mood::Asleep, petStage(v.age), false);
  if (v.age > 0 && v.dayWord) {
    char day[24];
    const int n = snprintf(day, sizeof(day), "%s %u", v.dayWord, static_cast<unsigned>(v.age));
    if (n > 0) {
      const Box& line = colophonAge(l);
      const size_t len = static_cast<size_t>(n) < sizeof(day) ? static_cast<size_t>(n) : sizeof(day) - 1;
      const int w = c.textWidth(Font::Fine, day, len);
      c.text(Font::Fine, line.x + (line.w - w) / 2, line.y + (line.h - c.lineHeight(Font::Fine)) / 2, day, len);
    }
  }
}

// A 32 px state glyph and its count in Read; returns the width.
int countWidth(const Canvas& c, const char* fig) { return GLYPH_M + GAP + c.textWidth(Font::Read, fig, strlen(fig)); }

void drawCount(Canvas& c, const Box& row, const int x, const ag::Glyph& g, const char* fig) {
  c.glyph(g, x, row.y + (row.h - g.size) / 2);
  c.text(Font::Read, x + g.size + GAP, row.y + (row.h - c.lineHeight(Font::Read)) / 2, fig, strlen(fig));
}

void drawCounts(Canvas& c, const Box& row, const ColophonView& v) {
  if (v.done == 0 && v.failed == 0) return;
  char done[8], failed[8];
  formatCount(done, sizeof(done), v.done);
  formatCount(failed, sizeof(failed), v.failed);
  const int w = (v.done ? countWidth(c, done) : 0) + (v.failed ? countWidth(c, failed) : 0) +
                (v.done && v.failed ? COUNT_GAP : 0);
  int x = row.x + (row.w - w) / 2;
  if (v.done) {
    drawCount(c, row, x, stateGlyph<32>(State::Done), done);
    x += countWidth(c, done) + COUNT_GAP;
  }
  if (v.failed) drawCount(c, row, x, stateGlyph<32>(State::Error), failed);
}

void drawFigures(Canvas& c, const Box& row, const ColophonView& v) {
  // Up to three tags, centred: files, lines, the agents' time. A figure nobody sent is left out.
  struct Tag {
    const ag::Glyph* glyph;
    char text[24];
    int w;
  } tags[3];
  int n = 0;
  if (v.figs & agentlink::TURN_FC) {
    tags[n].glyph = &ag::files24;
    formatCount(tags[n++].text, sizeof(tags[0].text), v.files);
  }
  if (v.figs & (agentlink::TURN_LA | agentlink::TURN_LR)) {
    tags[n].glyph = &ag::diff24;
    formatDiff(tags[n++].text, sizeof(tags[0].text), v.added, v.removed);
  }
  if (v.figs & agentlink::TURN_DUR) {
    tags[n].glyph = &ag::clock24;
    formatDuration(tags[n++].text, sizeof(tags[0].text), v.seconds);
  }
  int w = n > 1 ? (n - 1) * FIGURE_GAP : 0;
  for (int i = 0; i < n; ++i) {
    tags[i].w = GLYPH_S + GAP + c.textWidth(Font::Fine, tags[i].text, strlen(tags[i].text));
    w += tags[i].w;
  }
  int x = row.x + (row.w - w) / 2;
  for (int i = 0; i < n; ++i) {
    if (x + tags[i].w > row.right()) break;
    drawTag(c, Box{x, row.y, tags[i].w, row.h}, tags[i].glyph, tags[i].text);
    x += tags[i].w + FIGURE_GAP;
  }
}

void drawWeek(Canvas& c, const Box& row, const ColophonView& v) {
  // Seven pips, the oldest at the left, today at the right over a short rule: done for a day with a
  // finished turn, idle for one without. A run of two days or more is counted beside them in Label.
  const ag::Glyph* pips[COLOPHON_DAYS];
  for (int i = 0; i < COLOPHON_DAYS; ++i) {
    const int ago = COLOPHON_DAYS - 1 - i;
    pips[i] = &stateGlyph<16>(v.days & (1u << ago) ? State::Done : State::Idle);
  }
  char run[12] = "";
  if (v.streak >= 2) formatCount(run, sizeof(run), v.streak);
  const int pipsW = pipsWidth(COLOPHON_DAYS);
  const int runW = run[0] ? GAP_ZONE + c.textWidth(Font::Label, run, strlen(run)) : 0;
  const int x = row.x + (row.w - pipsW - runW) / 2;
  const Box at{x, row.y, pipsW, row.h};
  drawPips(c, at, pips, COLOPHON_DAYS, COLOPHON_DAYS);
  const int pipY = row.y + (row.h - PIP) / 2;
  c.fill(Box{at.right() - PIP, pipY + PIP + TODAY_RULE, PIP, W_LINE});
  if (run[0]) {
    c.text(Font::Label, at.right() + GAP_ZONE, row.y + (row.h - c.lineHeight(Font::Label)) / 2, run, strlen(run));
  }
}

}  // namespace

void layoutColophon(const Box& area, ColophonLayout& out) {
  out = ColophonLayout{};
  // The dial as large as the width allows, the rest stacked under it and the stack centred.
  const int side = area.w < 2 * DIAL_R ? area.w : 2 * DIAL_R;
  const int stack = side + GAP_ZONE + COUNTS_H + GAP + FIGURES_H + 2 * GAP_ZONE + WEEK_H;
  int y = area.y + (area.h > stack ? (area.h - stack) / 2 : 0);
  out.dial = Box{area.x + (area.w - side) / 2, y, side, side};
  y += side + GAP_ZONE;
  const Box col = column(area);
  out.counts = Box{col.x, y, col.w, COUNTS_H};
  y += COUNTS_H + GAP;
  out.figures = Box{col.x, y, col.w, FIGURES_H};
  y += FIGURES_H + 2 * GAP_ZONE;
  out.week = Box{col.x, y, col.w, WEEK_H};
}

Box colophonPet(const ColophonLayout& l) {
  const int cx = l.dial.x + l.dial.w / 2;
  const int cy = l.dial.y + l.dial.h / 2;
  return Box{cx - BLOT / 2, cy - BLOT / 2 - PET_LIFT, BLOT, BLOT};
}

Box colophonAge(const ColophonLayout& l) {
  const Box pet = colophonPet(l);
  return Box{pet.x, pet.bottom(), pet.w, PITCH_FINE};
}

void drawColophon(Canvas& canvas, const ColophonLayout& layout, const ColophonView& view) {
  drawDial(canvas, layout, view);
  drawCounts(canvas, layout.counts, view);
  drawFigures(canvas, layout.figures, view);
  drawWeek(canvas, layout.week, view);
}

}  // namespace agentui
