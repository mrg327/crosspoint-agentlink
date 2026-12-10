#include "AgentUi/Parts.h"

#include <cstdio>
#include <cstring>

#include "AgentUi/Text.h"

namespace agentui::v2 {

namespace {

int clampInt(const int v, const int lo, const int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void glyphCentred(Canvas& canvas, const Glyph& g, const Box& box, const bool ink = true) {
  canvas.glyph(g, box.x + (box.w - g.size) / 2, box.y + (box.h - g.size) / 2, ink);
}

// The hold mark or a check at the right end of `box`, in its top ROW_H; returns the x left of it.
int markRight(Canvas& canvas, const Box& box, const Glyph* g, const int right, const bool ink = true) {
  if (!g) return right;
  const int top = box.h > ROW_H ? ROW_H : box.h;
  canvas.glyph(*g, right - g->size, box.y + (top - g->size) / 2, ink);
  return right - g->size - GAP;
}

}  // namespace

Box column(const Box& area) { return Box{area.x + MARGIN, area.y, area.w - 2 * MARGIN, area.h}; }

// ---- Text in boxes

int textLeft(Canvas& canvas, const Font font, const Box& box, const char* text, const bool ink) {
  if (!text || !*text || box.w <= 0) return 0;
  char buf[96];
  const size_t n = fitText(canvas, font, text, strlen(text), box.w, Cut::End, buf, sizeof(buf));
  if (n == 0) return 0;
  canvas.text(font, box.x, box.y + (box.h - canvas.lineHeight(font)) / 2, buf, n, ink);
  return canvas.textWidth(font, buf, n);
}

int textRight(Canvas& canvas, const Font font, const Box& box, const char* text) {
  if (!text || !*text) return 0;
  const size_t n = strlen(text);
  const int w = canvas.textWidth(font, text, n);
  canvas.text(font, box.right() - w, box.y + (box.h - canvas.lineHeight(font)) / 2, text, n);
  return w;
}

void textLines(Canvas& canvas, const Font font, const Box* lines, const int count, const int indent, const char* text) {
  constexpr int CAP = 4;
  if (!text || !*text || count <= 0 || count >= CAP) return;
  const int width = lines[0].w - indent;
  if (width <= 0) return;
  LineSpan spans[CAP];
  const size_t len = strlen(text);
  const WrapResult r = wrapText(canvas, font, text, len, width, Wrap::Prose, spans, count + 1);
  const int n = static_cast<int>(r.count) < count ? static_cast<int>(r.count) : count;
  const bool more = static_cast<int>(r.count) > count || r.truncated;
  for (int i = 0; i < n; ++i) {
    const LineSpan& s = spans[i];
    const Box line{lines[i].x + (i == 0 ? indent : 0), lines[i].y, width, lines[i].h};
    if (i == n - 1 && more) {
      textLeft(canvas, font, line, text + s.off);
    } else if (s.len > 0) {
      canvas.text(font, line.x, line.y + (line.h - canvas.lineHeight(font)) / 2, text + s.off, s.len);
    }
  }
}

// ---- Head

void layoutHead(const Box& area, const HeadSpec& spec, HeadLayout& out) {
  out = HeadLayout{};
  const Box col = column(area);
  if (spec.slim) {
    out.head = Box{col.x, area.y, col.w, HEAD_SLIM_H};
    out.rule = Box{col.x, out.head.bottom() - W_LINE, col.w, W_LINE};
    Box row{col.x, area.y, col.w, HEAD_SLIM_H - W_LINE};
    if (spec.glyph) {
      out.glyph = row.cutLeft(GLYPH_M);
      row.cutLeft(GAP);
    }
    if (spec.pips) {
      out.pips = row.cutRight(SLIM_PIPS_W);
      row.cutRight(GAP);
    }
    out.name = row;
    return;
  }
  out.head = Box{col.x, area.y, col.w, HEAD_H};
  Box row = out.head;
  if (spec.back) out.back = row.cutLeft(BACK_W);
  if (spec.glyph) {
    // Beside back the glyph takes GLYPH_M, so the name starts at INDENT_PET; alone, the glyph column
    // and the name at INDENT_GLYPH.
    out.glyph = row.cutLeft(spec.back ? GLYPH_M : GLYPH_COL);
    row.cutLeft(GAP_ZONE);
  }
  // The right side from the edge, GAP between its things.
  if (spec.battery) out.battery = row.cutRight(BATTERY_SLOT_W);
  if (spec.pages > 1) {
    if (spec.battery) row.cutRight(GAP);
    out.dots = row.cutRight(dotsSlotWidth(spec.pages));
  }
  if (spec.timer) {
    if (spec.battery || spec.pages > 1) row.cutRight(GAP);
    out.timer = row.cutRight(TIMER_W);
  }
  // Marks the name has no room for are left out, the rightmost last.
  int n = spec.marks > HEAD_MARKS ? HEAD_MARKS : spec.marks;
  while (n > 0 && row.w - n * HEAD_MARK_W - GAP < HEAD_NAME_MIN) --n;
  for (int i = n - 1; i >= 0; --i) out.marks[i] = row.cutRight(HEAD_MARK_W);
  row.cutRight(GAP);
  out.name = row;
}

void drawHead(Canvas& canvas, const HeadLayout& layout, const HeadView& view) {
  if (layout.head.h == HEAD_SLIM_H) {
    if (view.glyph && !layout.glyph.empty()) glyphCentred(canvas, *view.glyph, layout.glyph);
    Box name = layout.name;
    const int w = textLeft(canvas, Font::FineBold, name, view.name);
    if (w > 0 && view.title) {
      name.cutLeft(w + GAP);
      textLeft(canvas, Font::Fine, name, view.title);
    }
    if (!layout.pips.empty() && view.pips && view.pipCount > 0) {
      drawPips(canvas, layout.pips, view.pips, view.pipCount, SLIM_PIPS, true);
    }
    drawRule(canvas, layout.rule);
    return;
  }
  if (view.back && !layout.back.empty()) glyphCentred(canvas, *view.back, layout.back);
  if (view.glyph && !layout.glyph.empty()) glyphCentred(canvas, *view.glyph, layout.glyph);
  textLeft(canvas, Font::Label, layout.name, view.name);
  for (int i = 0; i < HEAD_MARKS; ++i) {
    if (view.marks[i] && !layout.marks[i].empty()) glyphCentred(canvas, *view.marks[i], layout.marks[i]);
  }
  if (!layout.timer.empty()) drawTag(canvas, layout.timer, view.timerGlyph, view.timer);
  if (!layout.dots.empty()) drawPageDots(canvas, layout.dots, view.page, view.pages);
  if (!layout.battery.empty() && view.battery >= 0) drawBattery(canvas, layout.battery, view.battery);
}

void drawBattery(Canvas& canvas, const Box& slot, const int quarters) {
  constexpr int nub = 3;
  const Box body = slot.centred(BATTERY_W + nub, BATTERY_H);
  const Box outline{body.x, body.y, BATTERY_W, BATTERY_H};
  canvas.frame(outline, W_LINE);
  canvas.fill(Box{outline.right(), outline.y + 4, nub, BATTERY_H - 8});
  const int q = clampInt(quarters, 0, 4);
  if (q > 0) canvas.fill(Box{outline.x + 4, outline.y + 4, (BATTERY_W - 8) * q / 4, BATTERY_H - 8});
}

// ---- Lost band and rule

Box lostBand(const HeadLayout& head) { return Box{head.head.x, head.head.bottom(), head.head.w, UNIT}; }

void drawLostBand(Canvas& canvas, const Box& band) { canvas.hatch(band, UNIT); }

Box ruleAt(const Box& area, const int y) {
  const Box col = column(area);
  return Box{col.x, y, col.w, W_LINE};
}

void drawRule(Canvas& canvas, const Box& rule) {
  if (!rule.empty()) canvas.fill(rule);
}

// ---- Row

void layoutRow(const Box& box, const int h, const bool tag, RowLayout& out) {
  out = RowLayout{};
  out.row = Box{box.x, box.y, box.w, h};
  out.glyph = Box{box.x, box.y, GLYPH_COL, h};
  const int textX = box.x + INDENT_GLYPH;
  int textW = box.right() - textX;
  if (tag) {
    out.tag = Box{box.right() - TAG_W, box.y + UNIT, TAG_W, PITCH_LABEL};
    textW = out.tag.x - GAP - textX;
  }
  if (h >= ROW_H) {
    out.name = Box{textX, box.y + UNIT, textW, PITCH_LABEL};
    out.line = Box{textX, out.name.bottom(), textW, PITCH_FINE};
  } else {
    out.name = Box{textX, box.y + UNIT, textW, h - 2 * UNIT};
  }
}

Box underline(const Box& glyphBox, const int glyphSize) {
  return Box{glyphBox.x + (glyphBox.w - GLYPH_M) / 2, glyphBox.y + (glyphBox.h + glyphSize) / 2 + W_HEAVY, GLYPH_M,
             W_HEAVY};
}

void drawRow(Canvas& canvas, const RowLayout& layout, const RowView& view) {
  if (view.glyph) glyphCentred(canvas, *view.glyph, layout.glyph);
  // A name with no line under it is centred in the row, level with the glyph.
  const bool hasLine = !layout.line.empty() && view.line && *view.line;
  const Box name =
      hasLine || layout.line.empty() ? layout.name : Box{layout.name.x, layout.row.y, layout.name.w, layout.row.h};
  textLeft(canvas, view.nameFont, name, view.name);
  if (hasLine) textLeft(canvas, Font::Fine, layout.line, view.line);
  if (!layout.tag.empty() && (view.tagGlyph || view.tag)) drawTag(canvas, layout.tag, view.tagGlyph, view.tag);
  if (view.chosen) canvas.fill(underline(layout.glyph, view.glyph ? view.glyph->size : GLYPH_M));
}

// ---- Option row

void drawOption(Canvas& canvas, const Box& box, const OptionView& view) {
  const bool ink = !view.held;
  if (view.held) {
    canvas.roundFill(box, RADIUS);
  } else {
    canvas.roundFrame(box, RADIUS, view.picked ? W_HEAVY : W_LINE);
  }
  int right = box.right() - GAP_ZONE;
  if (view.picked) right = markRight(canvas, box, view.check, right, ink);
  right = markRight(canvas, box, view.hold, right, ink);
  const int top = box.h > ROW_H ? ROW_H : box.h;
  if (view.glyph) glyphCentred(canvas, *view.glyph, Box{box.x + UNIT, box.y, GLYPH_COL, top}, ink);
  const int x = box.x + (view.glyph ? INDENT_GLYPH : GAP_ZONE);
  const int w = right - x;
  if (view.line && box.h >= ROW_H) {
    textLeft(canvas, Font::Label, Box{x, box.y + UNIT, w, PITCH_LABEL}, view.text, ink);
    textLeft(canvas, Font::Fine, Box{x, box.y + UNIT + PITCH_LABEL, w, PITCH_FINE}, view.line, ink);
  } else {
    textLeft(canvas, Font::Label, Box{x, box.y, w, box.h}, view.text, ink);
  }
}

void drawCell(Canvas& canvas, const Box& box, const CellView& view) {
  const bool ink = !view.held;
  if (view.held) {
    canvas.roundFill(box, RADIUS);
  } else {
    canvas.roundFrame(box, RADIUS, W_LINE);
  }
  // The hold mark at the right end; the glyph and the word centred in what is left.
  Box room = box;
  if (view.hold) {
    room.cutRight(GAP);
    const Box mark = room.cutRight(view.hold->size);
    glyphCentred(canvas, *view.hold, mark, ink);
  }
  room = room.inset(GAP_ZONE, 0);
  const int g = view.glyph ? view.glyph->size : 0;
  int ww = view.word && *view.word ? canvas.textWidth(Font::Label, view.word, strlen(view.word)) : 0;
  if (ww > 0 && g + (g > 0 ? GAP : 0) + ww > room.w) ww = 0;  // never cut: the word goes whole or not at all
  const int groupW = g + (g > 0 && ww > 0 ? GAP : 0) + ww;
  int x = room.x + (room.w - groupW) / 2;
  if (view.glyph) {
    canvas.glyph(*view.glyph, x, box.y + (box.h - g) / 2, ink);
    if (view.chosen) {
      canvas.fill(underline(Box{x, box.y, g, box.h}, g), ink);
    }
    x += g + GAP;
  }
  if (ww > 0) {
    const Font f = Font::Label;
    canvas.text(f, x, box.y + (box.h - canvas.lineHeight(f)) / 2, view.word, strlen(view.word), ink);
  }
}

// ---- Bar

void layoutBar(const Box& area, BarLayout& out) {
  out = BarLayout{};
  const Box col = column(area);
  out.bar = Box{col.x, area.bottom() - CELL_H, col.w, CELL_H};
  const int side = (col.w - BAR_MORE_W - 2 * GAP) / 2 / UNIT * UNIT;
  const int y = out.bar.y;
  out.slots[static_cast<int>(Slot::Left)] = Box{col.x, y, side, CELL_H};
  const int moreX = col.x + side + GAP;
  const int rightX = col.right() - side;
  out.slots[static_cast<int>(Slot::More)] = Box{moreX, y, rightX - GAP - moreX, CELL_H};
  out.slots[static_cast<int>(Slot::Right)] = Box{rightX, y, side, CELL_H};
}

void drawBar(Canvas& canvas, const BarLayout& layout, const BarView& view) {
  for (int i = 0; i < BAR_SLOTS; ++i) {
    if (view.present[i]) drawCell(canvas, layout.slots[i], view.cells[i]);
  }
}

int barHit(const BarLayout& layout, const BarView& view, const int x, const int y) {
  for (int i = 0; i < BAR_SLOTS; ++i) {
    if (view.present[i] && layout.slots[i].contains(x, y)) return i;
  }
  return -1;
}

// ---- Dock

void layoutDock(const Box& area, const int count, DockLayout& out) {
  out = DockLayout{};
  const Box col = column(area);
  out.dock = Box{col.x, area.bottom() - DOCK_H, col.w, DOCK_H};
  out.count = clampInt(count, 0, DOCK_MAX);
  const int span = col.w - DOCK_CELL_W;
  for (int i = 0; i < out.count; ++i) {
    int x = col.x;
    if (out.count > 1)
      x = i == out.count - 1 ? col.right() - DOCK_CELL_W : col.x + i * span / (out.count - 1) / UNIT * UNIT;
    out.cells[i] = Box{x, out.dock.y, DOCK_CELL_W, DOCK_H};
  }
}

void drawDock(Canvas& canvas, const DockLayout& layout, const Glyph* const* glyphs, const int chosen) {
  for (int i = 0; i < layout.count; ++i) {
    if (!glyphs[i]) continue;
    glyphCentred(canvas, *glyphs[i], layout.cells[i]);
    if (i == chosen) canvas.fill(underline(layout.cells[i], glyphs[i]->size));
  }
}

int dockHit(const DockLayout& layout, const int x, const int y) {
  for (int i = 0; i < layout.count; ++i) {
    if (layout.cells[i].contains(x, y)) return i;
  }
  return -1;
}

// ---- Sheet

void layoutSheet(const Box& area, const int count, const bool* tall, SheetLayout& out) {
  out = SheetLayout{};
  const Box col = column(area);
  out.count = clampInt(count, 0, SHEET_ROWS);
  int h = 2 * UNIT;
  for (int i = 0; i < out.count; ++i) h += tall && tall[i] ? SHEET_TALL_H : ROW_H;
  out.sheet = Box{col.x, area.bottom() - h, col.w, h};
  int y = out.sheet.y + UNIT;
  for (int i = 0; i < out.count; ++i) {
    const int rh = tall && tall[i] ? SHEET_TALL_H : ROW_H;
    out.rows[i] = Box{col.x + UNIT, y, col.w - 2 * UNIT, rh};
    y += rh;
  }
}

void drawSheet(Canvas& canvas, const SheetLayout& layout, const SheetRow* rows, const int chosen) {
  canvas.fill(layout.sheet, false);
  canvas.roundFrame(layout.sheet, RADIUS, W_LINE);
  for (int i = 0; i < layout.count; ++i) {
    const Box& r = layout.rows[i];
    const SheetRow& row = rows[i];
    const bool ink = !row.held;
    if (row.held) canvas.roundFill(r, RADIUS);
    if (i == chosen || row.on) canvas.roundFrame(r, RADIUS, W_HEAVY, ink);
    const bool tall = r.h >= SHEET_TALL_H;
    // The first line: ROW_H in a short row, the Label's line in a tall one.
    const Box first = tall ? Box{r.x, r.y + UNIT, r.w, PITCH_LABEL} : Box{r.x, r.y, r.w, ROW_H};
    int right = r.right() - GAP_ZONE;
    if (row.on && row.check) {
      canvas.glyph(*row.check, right - row.check->size, first.y + (first.h - row.check->size) / 2, ink);
      right -= row.check->size + GAP;
    }
    if (row.hold) {
      const Box mark{right - row.hold->size, first.y + (first.h - row.hold->size) / 2, row.hold->size, row.hold->size};
      if (row.hint) canvas.roundFill(mark.inset(-UNIT / 2), RADIUS, ink);
      canvas.glyph(*row.hold, mark.x, mark.y, row.hint ? !ink : ink);
      right = mark.x - GAP;
    }
    for (int m = SHEET_MARKS - 1; m >= 0; --m) {
      if (!row.marks[m]) continue;
      const Glyph& g = *row.marks[m];
      canvas.glyph(g, right - g.size, first.y + (first.h - g.size) / 2, ink);
      right -= g.size + GAP;
    }
    if (row.glyph) glyphCentred(canvas, *row.glyph, Box{r.x, first.y, GLYPH_COL, first.h}, ink);
    const int x = r.x + INDENT_GLYPH;
    const int w = right - x;
    if (tall) {
      textLeft(canvas, Font::Label, Box{x, first.y, w, first.h}, row.text, ink);
      const int lw = r.right() - GAP_ZONE - x;
      for (int k = 0; k < 2; ++k) {
        textLeft(canvas, Font::Fine, Box{x, first.bottom() + k * PITCH_FINE, lw, PITCH_FINE}, row.lines[k], ink);
      }
    } else if (row.lines[0]) {
      textLeft(canvas, Font::Label, Box{x, r.y + UNIT, w, PITCH_LABEL}, row.text, ink);
      textLeft(canvas, Font::Fine, Box{x, r.y + UNIT + PITCH_LABEL, w, PITCH_FINE}, row.lines[0], ink);
    } else {
      textLeft(canvas, Font::Label, Box{x, r.y, w, ROW_H}, row.text, ink);
    }
  }
}

int sheetHit(const SheetLayout& layout, const int x, const int y) {
  for (int i = 0; i < layout.count; ++i) {
    if (layout.rows[i].contains(x, y)) return i;
  }
  return -1;
}

// ---- Gauge

void layoutGauge(const Box& box, GaugeLayout& out) {
  out = GaugeLayout{};
  out.gauge = Box{box.x, box.y, box.w, GAUGE_H};
  out.figure = Box{out.gauge.right() - FIGURE_W, box.y, FIGURE_W, GAUGE_H};
  out.track = Box{box.x, box.y, out.figure.x - GAP_ZONE - box.x, GAUGE_H};
}

void drawGauge(Canvas& canvas, const GaugeLayout& layout, const GaugeView& view) {
  const Box& t = layout.track;
  const int mid = t.y + t.h / 2;
  canvas.fill(Box{t.x, mid - W_LINE / 2, t.w, W_LINE});
  if (view.fill < 0) return;
  const auto at = [&t](const int permille) { return t.w * clampInt(permille, 0, 1000) / 1000; };
  const int fw = at(view.fill);
  if (fw > 0) canvas.fill(Box{t.x, mid - GAUGE_FILL_H / 2, fw, GAUGE_FILL_H});
  if (view.tail > view.fill) {
    const int tw = at(view.tail);
    if (tw > fw) canvas.hatch(Box{t.x + fw, mid - GAUGE_FILL_H / 2, tw - fw, GAUGE_FILL_H}, UNIT);
  }
  if (view.pace >= 0) {
    const int px = clampInt(t.x + at(view.pace) - W_LINE / 2, t.x, t.right() - W_LINE);
    canvas.fill(Box{px, mid - GAUGE_TICK_H / 2, W_LINE, GAUGE_TICK_H});
  }
  if (view.figure && *view.figure) {
    const Font f = Font::Label;
    const Box& b = layout.figure;
    const int w = canvas.textWidth(f, view.figure, strlen(view.figure));
    canvas.text(f, b.right() - w, b.y + (b.h - canvas.lineHeight(f)) / 2, view.figure, strlen(view.figure));
  }
}

// ---- Pips

int drawPips(Canvas& canvas, const Box& box, const Glyph* const* pips, const int count, const int max,
             const bool right) {
  if (count <= 0) return box.x;
  const int n = count > max ? max : count;
  // A mask wider than PIP (a first-pass 20 px mark) overhangs its slot evenly; keep it in `box`.
  int over = 0;
  for (int i = 0; i < n; ++i) {
    if (pips[i] && pips[i]->size > PIP + 2 * over) over = (pips[i]->size - PIP + 1) / 2;
  }
  const Box in = box.inset(over, 0);
  char more[16] = "";
  if (count > n) snprintf(more, sizeof(more), "+%d", count - n);
  const Font f = Font::Fine;
  const int tw = more[0] ? canvas.textWidth(f, more, strlen(more)) : 0;
  const int w = pipsWidth(n) + (tw > 0 ? GAP + tw : 0);
  int x = right ? in.right() - w : in.x;
  const int y = box.y + (box.h - PIP) / 2;
  for (int i = 0; i < n; ++i, x += PIP + PIP_GAP) {
    if (pips[i]) canvas.glyph(*pips[i], x + (PIP - pips[i]->size) / 2, y + (PIP - pips[i]->size) / 2);
  }
  x -= PIP_GAP;
  if (tw > 0) {
    x += GAP;
    canvas.text(f, x, box.y + (box.h - canvas.lineHeight(f)) / 2, more, strlen(more));
    x += tw;
  }
  return tw > 0 ? x : x + over;
}

// ---- Page dots

int dotsSlotWidth(const int pages) {
  if (pages <= 1) return 0;
  if (pages > MAX_DOTS) return TOUCH_MIN;
  const int w = pages * DOT + (pages - 1) * DOT_GAP;
  const int slot = (w + UNIT - 1) / UNIT * UNIT;
  return slot < TOUCH_MIN ? TOUCH_MIN : slot;
}

void drawPageDots(Canvas& canvas, const Box& box, const int page, const int pages) {
  if (pages <= 1) return;
  if (pages > MAX_DOTS) {
    char text[28];
    snprintf(text, sizeof(text), "%d / %d", page + 1, pages);
    const Font f = Font::Fine;
    const int w = canvas.textWidth(f, text, strlen(text));
    canvas.text(f, box.right() - w, box.y + (box.h - canvas.lineHeight(f)) / 2, text, strlen(text));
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
      canvas.roundFrame(d, DOT / 2, W_LINE);
    }
  }
}

// ---- Notice line

Box noticeLine(const Box& area) {
  const Box col = column(area);
  return Box{col.x, area.bottom() - CELL_H - GAP - FOOT_H, col.w, FOOT_H};
}

void drawNotice(Canvas& canvas, const Box& line, const Glyph* glyph, const char* text) {
  if (glyph) glyphCentred(canvas, *glyph, Box{line.x, line.y, GLYPH_COL, line.h});
  textLeft(canvas, Font::Fine, Box{line.x + INDENT_GLYPH, line.y, line.w - INDENT_GLYPH, line.h}, text);
}

// ---- Dog-ear

Box dogEar(const Box& text) { return Box{text.right() - GLYPH_S, text.bottom() - GLYPH_S, GLYPH_S, GLYPH_S}; }

void drawDogEar(Canvas& canvas, const Box& ear) {
  // The corner folded over: the fold from bottom left to top right, the flap's two edges meeting at
  // the top left. A line's ends sit W_LINE / 2 inside the box so its stroke stays in it.
  const int h = W_LINE / 2;
  const int x0 = ear.x + h, y0 = ear.y + h, x1 = ear.right() - h, y1 = ear.bottom() - h;
  canvas.line(x0, y1, x1, y0, W_LINE);
  canvas.line(x0, y0, x1, y0, W_LINE);
  canvas.line(x0, y0, x0, y1, W_LINE);
}

// ---- Tag

int drawTag(Canvas& canvas, const Box& box, const Glyph* glyph, const char* word) {
  const Font f = Font::Fine;
  const int g = glyph ? glyph->size : 0;
  const int room = box.w - (g > 0 ? g + GAP : 0);
  char buf[32];
  size_t n = 0;
  if (word && *word && room > 0) n = fitText(canvas, f, word, strlen(word), room, Cut::End, buf, sizeof(buf));
  const int ww = n > 0 ? canvas.textWidth(f, buf, n) : 0;
  const int w = g + (g > 0 && ww > 0 ? GAP : 0) + ww;
  int x = box.right() - w;
  if (glyph) {
    canvas.glyph(*glyph, x, box.y + (box.h - g) / 2);
    x += g + GAP;
  }
  if (ww > 0) canvas.text(f, x, box.y + (box.h - canvas.lineHeight(f)) / 2, buf, n);
  return w;
}

// ---- Pet

Box petBox(const Box& zone) { return Box{zone.x, zone.y, PET, PET}; }

void drawPet(Canvas& canvas, const Box& box, const Mood mood, const uint8_t stage, const bool waking) {
  // Three layers: the body for his age, the face in white over it, the mood's mark at his upper left.
  canvas.glyph(petBody(stage), box.x, box.y);
  canvas.glyph(petFace(mood, waking), box.x + BLOT_FACE_X, box.y + BLOT_FACE_Y, false);
  if (const Glyph* mark = petMark(mood)) canvas.glyph(*mark, box.x + BLOT_MARK_AT, box.y + BLOT_MARK_AT);
}

}  // namespace agentui::v2
