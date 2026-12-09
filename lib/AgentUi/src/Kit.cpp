#include "AgentUi/Kit.h"

#include <cstdio>
#include <cstring>

#include "AgentUi/Kinds.h"
#include "AgentUi/Text.h"

namespace agentui {

namespace {

int clampInt(const int v, const int lo, const int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void glyphCentred(Canvas& canvas, const agentglyph::Glyph& g, const Box& box, const bool ink = true) {
  canvas.glyph(g, box.x + (box.w - g.size) / 2, box.y + (box.h - g.size) / 2, ink);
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
        break;
      case Pip::Failed:
        canvas.line(p.x + 1, p.y + 1, p.right() - 2, p.bottom() - 2, W_HAIR + 1);
        canvas.line(p.right() - 2, p.y + 1, p.x + 1, p.bottom() - 2, W_HAIR + 1);
        break;
    }
  }
}

// ---- Ribbon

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
    // A main call sits on the rule; a sub-agent's is raised above it.
    const int gy = c.sub ? box.y + 2 : ruleY - g.size / 2;
    const Box patch{gx - 2, gy - 2, g.size + 4, g.size + 4};
    if (c.failed) {
      canvas.roundFill(patch, 4);
      canvas.glyph(g, gx, gy, false);
    } else {
      clearPatch(canvas, patch);
      canvas.glyph(g, gx, gy);
    }
    // A call still running: a short bar under it.
    if (c.running) canvas.fill(Box{gx, box.bottom() - W_RULE, g.size, W_RULE});
  }
}

}  // namespace agentui
