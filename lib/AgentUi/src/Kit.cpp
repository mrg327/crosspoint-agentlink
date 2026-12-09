#include "AgentUi/Kit.h"

#include <cstdio>
#include <cstring>

#include "AgentUi/Format.h"
#include "AgentUi/Kinds.h"
#include "AgentUi/Text.h"

namespace agentui {

namespace {

int clampInt(const int v, const int lo, const int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void glyphCentred(Canvas& canvas, const agentglyph::Glyph& g, const Box& box, const bool ink = true) {
  canvas.glyph(g, box.x + (box.w - g.size) / 2, box.y + (box.h - g.size) / 2, ink);
}

void glyphMid(Canvas& canvas, const agentglyph::Glyph& g, const int x, const Box& row) {
  canvas.glyph(g, x, row.y + (row.h - g.size) / 2);
}

// One line of text at the left of `box`, vertically centred, cut to its width; returns the width.
int textLeft(Canvas& canvas, const Font font, const Box& box, const char* text, const Cut cut) {
  if (!text || !*text || box.w <= 0) return 0;
  char buf[64];
  const size_t n = fitText(canvas, font, text, strlen(text), box.w, cut, buf, sizeof(buf));
  if (n == 0) return 0;
  canvas.text(font, box.x, box.y + (box.h - canvas.lineHeight(font)) / 2, buf, n);
  return canvas.textWidth(font, buf, n);
}

// One line of text centred in `box` (cut at the end to its width).
void textCentred(Canvas& canvas, const Box& box, const char* text, const Font font, const bool ink = true) {
  if (!text || !*text) return;
  char buf[64];
  const size_t n = fitText(canvas, font, text, strlen(text), box.w, Cut::End, buf, sizeof(buf));
  if (n == 0) return;
  const int w = canvas.textWidth(font, buf, n);
  canvas.text(font, box.x + (box.w - w) / 2, box.y + (box.h - canvas.lineHeight(font)) / 2, buf, n, ink);
}

}  // namespace

// ---- Rail

void layoutRail(const Box& area, const uint8_t markCount, RailLayout& out) {
  out = RailLayout{};
  Box rest = area;
  out.rail = rest.cutTop(RAIL_H);
  Box row = out.rail;
  out.back = row.cutLeft(BACK_W);
  out.battery = row.cutRight(BATTERY_SLOT_W);
  const int n = markCount > RAIL_MARKS ? RAIL_MARKS : markCount;
  for (int i = n - 1; i >= 0; --i) out.marks[i] = row.cutRight(MARK_W);
  row.cutRight(GAP);
  out.title = row;
}

void drawRail(Canvas& canvas, const RailLayout& layout, const RailView& view) {
  if (view.back) glyphCentred(canvas, agentglyph::back28, layout.back);
  Box title = layout.title;
  if (view.titleGlyph) {
    const Box g = title.cutLeft(view.titleGlyph->size);
    glyphCentred(canvas, *view.titleGlyph, g);
    title.cutLeft(GAP);
  }
  if (view.title && *view.title) {
    char buf[96];
    const Font f = view.titleFont;
    const size_t n = fitText(canvas, f, view.title, strlen(view.title), title.w, Cut::End, buf, sizeof(buf));
    canvas.text(f, title.x, title.y + (title.h - canvas.lineHeight(f)) / 2, buf, n);
  }
  const int n = view.markCount > RAIL_MARKS ? RAIL_MARKS : view.markCount;
  for (int i = 0; i < n; ++i) {
    if (view.marks[i]) glyphCentred(canvas, *view.marks[i], layout.marks[i]);
  }
  if (view.battery >= 0) drawBattery(canvas, layout.battery, view.battery);
  const Box& r = layout.rail;
  canvas.fill(Box{r.x, r.bottom() - W_HAIR, r.w, W_HAIR});
}

// ---- Battery

void drawBattery(Canvas& canvas, const Box& slot, const int quarters) {
  constexpr int nub = 3;
  const Box body = slot.centred(BATTERY_W + nub, BATTERY_H);
  const Box outline{body.x, body.y, BATTERY_W, BATTERY_H};
  canvas.frame(outline, W_HAIR);
  canvas.fill(Box{outline.right(), outline.y + 4, nub, BATTERY_H - 8});
  const int q = clampInt(quarters, 0, 4);
  if (q > 0) canvas.fill(Box{outline.x + 4, outline.y + 4, (BATTERY_W - 8) * q / 4, BATTERY_H - 8});
}

// ---- Card

void drawCard(Canvas& canvas, const Box& box, const CardStyle style) {
  switch (style) {
    case CardStyle::Plain:
      canvas.roundFrame(box, R_CARD, W_HAIR);
      break;
    case CardStyle::Hero:
      canvas.roundFrame(box, R_CARD, W_RULE);
      break;
    case CardStyle::NeedsYou:
      canvas.roundFrame(box, R_CARD, W_HEAVY);
      // The corner tab: a black quarter at the top left, inside the frame's corner.
      canvas.roundFill(Box{box.x, box.y, 40, 20}, R_CARD);
      canvas.fill(Box{box.x + R_CARD, box.y, 40 - R_CARD, 20});
      break;
  }
}

// ---- Buttons

void drawButton(Canvas& canvas, const Box& box, const ButtonStyle style, const agentglyph::Glyph* glyph,
                const bool armed, const char* figure) {
  bool inkOnTop = true;  // the glyph's colour
  switch (style) {
    case ButtonStyle::Primary:
      if (armed) {
        canvas.roundFrame(box, R_BTN, W_HEAVY);
      } else {
        canvas.roundFill(box, R_BTN);
        inkOnTop = false;
      }
      break;
    case ButtonStyle::Outline:
    case ButtonStyle::Quiet:
      if (armed) {
        canvas.roundFill(box, R_BTN);
        inkOnTop = false;
      } else {
        canvas.roundFrame(box, R_BTN, style == ButtonStyle::Outline ? W_RULE : W_HAIR);
      }
      break;
    case ButtonStyle::Off:
      canvas.roundFrame(box, R_BTN, W_HAIR);
      canvas.hatch(box.inset(W_HAIR + 2));
      break;
  }
  // The glyph and the figure, centred together.
  const int gw = glyph ? glyph->size : 0;
  const size_t flen = figure ? strlen(figure) : 0;
  char buf[32];
  size_t n = 0;
  int tw = 0;
  if (flen > 0) {
    const int room = box.w - 2 * PAD - (gw ? gw + GAP : 0);
    n = fitText(canvas, Font::LabelBold, figure, flen, room, Cut::End, buf, sizeof(buf));
    tw = n ? canvas.textWidth(Font::LabelBold, buf, n) : 0;
  }
  const int total = gw + (gw && tw ? GAP : 0) + tw;
  int x = box.x + (box.w - total) / 2;
  if (style == ButtonStyle::Off)
    clearPatch(canvas, Box{x - 4, box.y + (box.h - (gw > 30 ? gw : 30)) / 2 - 4, total + 8, (gw > 30 ? gw : 30) + 8});
  if (glyph) {
    canvas.glyph(*glyph, x, box.y + (box.h - gw) / 2, inkOnTop);
    x += gw + (tw ? GAP : 0);
  }
  if (n) {
    canvas.text(Font::LabelBold, x, box.y + (box.h - canvas.lineHeight(Font::LabelBold)) / 2, buf, n, inkOnTop);
  }
}

// ---- Bar

void drawBar(Canvas& canvas, const Box& box, const BarSpec& bar) {
  const Box track{box.x, box.y + BAR_TICK_H, box.w, BAR_TRACK_H};
  canvas.frame(track, W_HAIR);
  const Box inner = track.inset(W_HAIR);
  if (bar.fill < 0) {
    // Unknown: an empty track with a dash in the middle.
    const int dash = 16;
    canvas.fill(Box{inner.x + (inner.w - dash) / 2, inner.y + (inner.h - W_RULE) / 2, dash, W_RULE});
    return;
  }
  const int fillW = inner.w * clampInt(bar.fill, 0, 1000) / 1000;
  if (fillW > 0) canvas.fill(Box{inner.x, inner.y, fillW, inner.h});
  if (bar.tail > bar.fill) {
    const int tailW = inner.w * clampInt(bar.tail, 0, 1000) / 1000 - fillW;
    if (tailW > 0) canvas.hatch(Box{inner.x + fillW, inner.y, tailW, inner.h}, 4);
  }
  if (bar.pace >= 0) {
    const int px = inner.x + inner.w * clampInt(bar.pace, 0, 1000) / 1000;
    const int tx = clampInt(px - 1, box.x, box.right() - W_HAIR);
    canvas.fill(Box{tx, box.y, W_HAIR, BAR_TICK_H + W_HAIR});
  }
}

// ---- Chip

int chipWidth(const Canvas& canvas, const agentglyph::Glyph* glyph, const char* text, const Font font) {
  const int tw = text && *text ? canvas.textWidth(font, text, strlen(text)) : 0;
  const int gw = glyph ? glyph->size : 0;
  return gw + (gw && tw ? 4 : 0) + tw;
}

int drawChip(Canvas& canvas, const Box& box, const agentglyph::Glyph* glyph, const char* text, const Font font) {
  int x = box.x;
  if (glyph) {
    if (glyph->size > box.w) return 0;
    canvas.glyph(*glyph, x, box.y + (box.h - glyph->size) / 2);
    x += glyph->size + 4;
  }
  if (text && *text) {
    char buf[32];
    const size_t n = fitText(canvas, font, text, strlen(text), box.right() - x, Cut::End, buf, sizeof(buf));
    if (n) {
      canvas.text(font, x, box.y + (box.h - canvas.lineHeight(font)) / 2, buf, n);
      x += canvas.textWidth(font, buf, n);
    } else if (glyph) {
      x -= 4;
    }
  } else if (glyph) {
    x -= 4;
  }
  return x - box.x;
}

// ---- Pill

void drawPill(Canvas& canvas, const Box& box, const char* text, const Font font) {
  canvas.roundFrame(box, box.h / 2 < R_CHIP ? box.h / 2 : R_CHIP, W_HAIR);
  textCentred(canvas, box.inset(R_CHIP / 2 + W_HAIR, 0), text, font);
}

// ---- Page dots

void drawPageDots(Canvas& canvas, const Box& box, const int page, const int pages) {
  if (pages <= 1) return;
  if (pages > MAX_DOTS) {
    char text[28];
    snprintf(text, sizeof(text), "%d / %d", page + 1, pages);
    textCentred(canvas, box, text, Font::Label);
    return;
  }
  const int w = pages * DOT + (pages - 1) * DOT_GAP;
  int x = box.x + (box.w - w) / 2;
  const int y = box.y + (box.h - DOT) / 2;
  for (int i = 0; i < pages; ++i, x += DOT + DOT_GAP) {
    const Box d{x, y, DOT, DOT};
    if (i == page) {
      canvas.roundFill(d, DOT / 2);
    } else {
      canvas.roundFrame(d, DOT / 2, W_HAIR);
    }
  }
}

// ---- Hatch

void drawHatch(Canvas& canvas, const Box& box) { canvas.hatch(box, 8); }

void clearPatch(Canvas& canvas, const Box& box) { canvas.fill(box, false); }

void drawHoldMarkOn(Canvas& canvas, const Box& box, const bool onInk, const uint32_t holdMs) {
  if (holdMs == 0) return;
  const agentglyph::Glyph& g = holdMs > 1000 ? agentglyph::hold_long20 : agentglyph::hold20;
  canvas.glyph(g, box.right() - g.size - GAP, box.bottom() - g.size - GAP, !onInk);
}

void drawHoldMark(Canvas& canvas, const Box& button, const ButtonStyle style, const bool armed, const uint32_t holdMs,
                  const bool inverted) {
  if (holdMs == 0 || style == ButtonStyle::Off) return;
  // The ground under the corner, as drawButton() fills it.
  const bool onInk = style == ButtonStyle::Primary ? !armed : armed;
  if (inverted) {
    const Box spot{button.right() - 20 - GAP - 4, button.bottom() - 20 - GAP - 4, 28, 28};
    canvas.roundFill(spot, R_CHIP, !onInk);
    drawHoldMarkOn(canvas, button, !onInk, holdMs);
    return;
  }
  drawHoldMarkOn(canvas, button, onInk, holdMs);
}

void drawRefusedMark(Canvas& canvas, const Box& button, const bool onInk) {
  // A 4 px frame of 12 px dashes, 6 px in.
  const Box f = button.inset(6);
  constexpr int W = W_RULE, DASH = 12, SKIP = 8;
  for (int x = f.x + R_CHIP; x < f.right() - R_CHIP; x += DASH + SKIP) {
    const int w = x + DASH < f.right() - R_CHIP ? DASH : f.right() - R_CHIP - x;
    canvas.fill(Box{x, f.y, w, W}, !onInk);
    canvas.fill(Box{x, f.bottom() - W, w, W}, !onInk);
  }
  for (int y = f.y + R_CHIP; y < f.bottom() - R_CHIP; y += DASH + SKIP) {
    const int h = y + DASH < f.bottom() - R_CHIP ? DASH : f.bottom() - R_CHIP - y;
    canvas.fill(Box{f.x, y, W, h}, !onInk);
    canvas.fill(Box{f.right() - W, y, W, h}, !onInk);
  }
  const Box spot{button.right() - 20 - GAP - 4, button.y + GAP, 28, 28};
  canvas.roundFill(spot, R_CHIP, onInk);
  canvas.glyph(agentglyph::warn20, spot.x + 4, spot.y + 4, !onInk);
}

const agentglyph::Glyph* refusalGlyph(const char* reason) {
  if (!reason || !*reason) return nullptr;
  const auto has = [reason](const char* w) { return strstr(reason, w) != nullptr; };
  if (has("too short")) return &agentglyph::hold20;
  if (has("no pending request") || has("not that session's request") || has("unknown session") || has("stale")) {
    return &agentglyph::hourglass20;
  }
  if (has("focus unsupported") || has("no window") || has("no terminal") || has("cannot be typed")) {
    return &agentglyph::monitor20;
  }
  return nullptr;
}

bool drawNoticeRow(Canvas& canvas, const Box& row, const char* refusal, const char* holdText, const bool centred) {
  const bool refused = refusal && *refusal;
  if (row.empty() || (!refused && !(holdText && *holdText))) return false;
  const agentglyph::Glyph& mark = refused ? agentglyph::warn20 : agentglyph::hold20;
  const agentglyph::Glyph* second = refused ? refusalGlyph(refusal) : nullptr;
  const char* text = refused ? refusal : holdText;
  char buf[64];
  size_t n = 0;
  int w = 20 + GAP;
  if (second) {
    w += second->size;
  } else {
    n = fitText(canvas, Font::Label, text, strlen(text), row.w - 2 * PAD - w, Cut::End, buf, sizeof(buf));
    w += canvas.textWidth(Font::Label, buf, n);
  }
  const int x = centred ? row.x + (row.w - w) / 2 : row.x;
  canvas.glyph(mark, x, row.y + (row.h - 20) / 2);
  if (second) {
    canvas.glyph(*second, x + 20 + GAP, row.y + (row.h - second->size) / 2);
  } else if (n) {
    canvas.text(Font::Label, x + 20 + GAP, row.y + (row.h - LINE_H[static_cast<int>(Font::Label)]) / 2, buf, n);
  }
  return true;
}

// ---- Tabs

Box tabBox(const Box& box, const int count, const int index) {
  if (count <= 0) return Box{};
  const int x0 = box.x + box.w * index / count;
  const int x1 = box.x + box.w * (index + 1) / count;
  return Box{x0, box.y, x1 - x0, box.h};
}

void drawTabs(Canvas& canvas, const Box& box, const agentglyph::Glyph* const* glyphs, const int count,
              const int active) {
  const int n = count > MAX_TABS ? MAX_TABS : count;
  for (int i = 0; i < n; ++i) {
    const Box cell = tabBox(box, n, i);
    if (glyphs[i]) glyphCentred(canvas, *glyphs[i], Box{cell.x, cell.y, cell.w, cell.h - W_HEAVY});
    if (i > 0) canvas.fill(Box{cell.x - 1, cell.y + 12, W_HAIR, cell.h - 24});
    if (i == active) canvas.fill(Box{cell.x + PAD, cell.bottom() - W_HEAVY, cell.w - 2 * PAD, W_HEAVY});
  }
  canvas.fill(Box{box.x, box.bottom() - W_HAIR, box.w, W_HAIR});
}

// ---- Pips

void drawPips(Canvas& canvas, const Box& box, const Pip* pips, const int count) {
  int n = count > MAX_PIPS ? MAX_PIPS : count;
  while (n > 0 && pipsWidth(n) > box.w) --n;
  int x = box.right() - PIP;
  const int y = box.y + (box.h - PIP) / 2;
  for (int i = 0; i < n; ++i, x -= PIP + PIP_GAP) {
    const Box p{x, y, PIP, PIP};
    switch (pips[i]) {
      case Pip::NeedsYou:
        canvas.roundFill(p, PIP / 2);
        break;
      case Pip::Working:
        canvas.roundFrame(p, PIP / 2, W_HAIR);
        canvas.fill(Box{p.x + PIP / 2, p.y + 2, PIP / 2 - 2, PIP - 4});
        break;
      case Pip::Finished:
        canvas.roundFrame(p, PIP / 2, W_HAIR);
        canvas.roundFill(Box{p.x + 4, p.y + 4, PIP - 8, PIP - 8}, 2);
        break;
      case Pip::More:
        canvas.fill(Box{p.x, p.y + PIP / 2 - 1, PIP, W_HAIR});
        canvas.fill(Box{p.x + PIP / 2 - 1, p.y, W_HAIR, PIP});
        break;
      case Pip::Failed:
        canvas.line(p.x + 1, p.y + 1, p.right() - 2, p.bottom() - 2, W_HAIR + 1);
        canvas.line(p.right() - 2, p.y + 1, p.x + 1, p.bottom() - 2, W_HAIR + 1);
        break;
    }
  }
}

// ---- Ribbon

RibbonCall ribbonCall(const uint16_t node) {
  RibbonCall c;
  const uint8_t k = agentlink::graphKind(node);
  c.kind = k < KIND_COUNT ? k : static_cast<uint8_t>(KIND_OTHER);
  c.sub = agentlink::graphLane(node) != 0;
  c.failed = agentlink::graphState(node) == 2;
  c.running = agentlink::graphState(node) == 0;
  return c;
}

uint8_t stepCallKind(const agentlink::Step step) {
  switch (step) {
    case agentlink::Step::Edit:
      return KIND_EDIT;
    case agentlink::Step::Run:
      return KIND_SHELL;
    case agentlink::Step::Read:
      return KIND_READ;
    case agentlink::Step::Search:
      return KIND_SEARCH;
    case agentlink::Step::Web:
      return KIND_WEB;
    default:
      return KIND_OTHER;
  }
}

int ribbonFrom(const agentlink::Session& s, const agentlink::Graph* g, RibbonCall* out, const int cap) {
  if (g && g->sid == s.sid && g->count > 0) {
    const int n = g->count < cap ? g->count : cap;
    for (int i = 0; i < n; ++i) out[i] = ribbonCall(g->nodes[g->count - n + i]);
    return n;
  }
  int n = 0;
  for (int i = static_cast<int>(agentlink::MAX_STEPS) - 1; i >= 0 && n < cap; --i) {
    if (s.steps[i] == agentlink::Step::None) continue;
    RibbonCall& c = out[n++];
    c = RibbonCall{};
    c.kind = stepCallKind(s.steps[i]);
    c.running = i == 0 && s.ok == agentlink::StepOk::Running;
    c.failed = i == 0 && s.ok == agentlink::StepOk::Failed;
  }
  return n;
}

void drawRibbon(Canvas& canvas, const Box& box, const RibbonCall* calls, const int count) {
  const int ruleY = box.y + 30;
  canvas.fill(Box{box.x, ruleY, box.w, W_HAIR});
  const int fit = box.w / RIBBON_STEP;
  const int n = count < fit ? count : fit;
  int x = box.right() - RIBBON_STEP;
  for (int i = 0; i < n; ++i, x -= RIBBON_STEP) {
    const RibbonCall& c = calls[count - 1 - i];
    const agentglyph::Glyph& g = c.sub ? kindGlyph<20>(c.kind) : kindGlyph<28>(c.kind);
    const int gx = x + (RIBBON_STEP - g.size) / 2;
    // A main call sits on the rule; a sub-agent's is smaller and its centre 8 px higher.
    const int cy = c.sub ? ruleY - 8 : ruleY;
    const int gy = cy - g.size / 2;
    clearPatch(canvas, Box{gx - 2, gy - 2, g.size + 4, g.size + 4});
    canvas.glyph(g, gx, gy);
    // The call still running: a ring around it.
    if (c.running) {
      const int r = g.size / 2 + 3;
      canvas.roundFrame(Box{gx + g.size / 2 - r, cy - r, 2 * r, 2 * r}, r, W_HAIR);
    }
    if (c.failed) drawSmallCross(canvas, gx + g.size - SMALL_CROSS / 2, gy - SMALL_CROSS / 2);
  }
}

// ---- Marks on a call

void drawSmallCross(Canvas& canvas, const int x, const int y) {
  canvas.fill(Box{x, y, SMALL_CROSS, SMALL_CROSS}, false);
  canvas.line(x + 2, y + 2, x + SMALL_CROSS - 3, y + SMALL_CROSS - 3, W_HAIR);
  canvas.line(x + SMALL_CROSS - 3, y + 2, x + 2, y + SMALL_CROSS - 3, W_HAIR);
}

void drawDottedRing(Canvas& canvas, const int cx, const int cy, const int r) {
  // Twelve dots, every 30 degrees (cosines in thousandths).
  static constexpr int16_t COS[12] = {1000, 866, 500, 0, -500, -866, -1000, -866, -500, 0, 500, 866};
  for (int i = 0; i < 12; ++i) {
    const int dx = r * COS[i] / 1000;
    const int dy = r * COS[(i + 9) % 12] / 1000;
    canvas.fill(Box{cx + dx - 2, cy + dy - 2, 4, 4});
  }
}

// ---- Figures

TurnChips turnChipsOf(const agentlink::TurnFigures& t) {
  TurnChips c;
  c.has = t.has;
  c.tp = t.tp;
  c.fc = t.fc;
  c.la = t.la;
  c.lr = t.lr;
  c.dur = t.dur;
  return c;
}

uint8_t exitCodeOf(const agentlink::Session& s) {
  if (s.exit == agentlink::EXIT_NONE || s.exit < 0) return NO_EXIT;
  return static_cast<uint8_t>(s.exit > 254 ? 254 : s.exit);
}

int drawTurnChips(Canvas& c, const Box& row, const TurnChips& t, const Font f) {
  int x = row.x;
  char fig[24];
  const auto chip = [&](const agentglyph::Glyph* g, const char* text) {
    if (x >= row.right()) return;
    const int w = chipWidth(c, g, text, f);
    if (x + w > row.right()) return;
    drawChip(c, Box{x, row.y, w, row.h}, g, text, f);
    x += w + 16;
  };
  if (t.has & agentlink::TURN_FC) {
    formatCount(fig, sizeof(fig), t.fc);
    chip(&agentglyph::files20, fig);
  }
  if (t.has & (agentlink::TURN_LA | agentlink::TURN_LR)) {
    char a[10], r[10];
    formatCount(a, sizeof(a), t.la);
    formatCount(r, sizeof(r), t.lr);
    snprintf(fig, sizeof(fig), "+%s -%s", a, r);
    chip(nullptr, fig);
  }
  if (t.has & agentlink::TURN_TP) {
    // The tests' mark and the outcome's.
    if (x + 44 <= row.right()) {
      glyphMid(c, agentglyph::tests20, x, row);
      glyphMid(c, t.tp ? agentglyph::check20 : agentglyph::cross20, x + 24, row);
      x += 44 + 16;
    }
  }
  if (t.has & agentlink::TURN_DUR) {
    formatDuration(fig, sizeof(fig), t.dur);
    chip(&agentglyph::clock20, fig);
  }
  return x;
}

int drawCtxBar(Canvas& c, const Box& row, const uint8_t ctx, const int barW) {
  if (ctx == CTX_NONE) return 0;
  char fig[6];
  snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(ctx));
  const int fw = c.textWidth(Font::Tiny, fig, strlen(fig));
  const int x = row.right() - fw;
  c.text(Font::Tiny, x, row.y + (row.h - c.lineHeight(Font::Tiny)) / 2, fig, strlen(fig));
  const Box bar{x - 6 - barW, row.y + (row.h - 8) / 2, barW, 8};
  c.frame(bar, W_HAIR);
  const Box inner = bar.inset(W_HAIR);
  const int fw2 = inner.w * clampInt(ctx, 0, 100) / 100;
  if (fw2 > 0) c.fill(Box{inner.x, inner.y, fw2, inner.h});
  return fw + 6 + barW;
}

void drawMetaLine(Canvas& c, const Box& meta, const MetaLine& m) {
  Box row = meta;
  if (m.model && m.model[0]) {
    const int w = textLeft(c, Font::Tiny, row, m.model, Cut::End);
    row.cutLeft(w + PAD);
  }
  if (const agentglyph::Glyph* g = modeGlyph(m.pm)) {
    glyphMid(c, *g, row.x, row);
    row.cutLeft(g->size + PAD);
  }
  // The pull request first at the right of what is left, so a long branch is what gets cut.
  if (m.pr > 0) {
    char fig[12];
    snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(m.pr));
    const agentglyph::Glyph* state = m.prs == AL_PR_STATE_APPROVED  ? &agentglyph::check20
                                     : m.prs == AL_PR_STATE_CHANGES ? &agentglyph::cross20
                                                                    : nullptr;
    const int w = chipWidth(c, &agentglyph::pr20, fig, Font::Label) + (state ? 24 : 0);
    if (w <= row.w) {
      const Box b = row.cutRight(w);
      const int drawn = drawChip(c, Box{b.x, b.y, w, b.h}, &agentglyph::pr20, fig, Font::Label);
      if (state) glyphMid(c, *state, b.x + drawn + 4, b);
      row.cutRight(PAD);
    }
  }
  if (m.branch && m.branch[0] && row.w > 20 + 4 + 24) {
    glyphMid(c, agentglyph::git20, row.x, row);
    row.cutLeft(24);
    textLeft(c, Font::Label, row, m.branch, Cut::Middle);
  }
}

}  // namespace agentui
