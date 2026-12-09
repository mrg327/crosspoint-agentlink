#if defined(CROSSPOINT_AGENTLINK)
#include "AgentCanvas.h"

#include <AgentUi/Glyphs.h>
#include <AgentUi/Text.h>
#include <GfxRenderer.h>

#include <cstring>

#include "fontIds.h"

using agentui::Box;
using agentui::Font;

namespace {

struct Face {
  int id;
  EpdFontFamily::Style style;
};

// PLAN 6.2: Title Noto Sans 16 bold; Body Noto Sans 14; Label Ubuntu Sans 12; Code Ubuntu Sans 10;
// Tiny the small UI font.
Face face(const Font font) {
  switch (font) {
    case Font::Title:
      return {NOTOSANS_16_FONT_ID, EpdFontFamily::BOLD};
    case Font::Body:
      return {NOTOSANS_14_FONT_ID, EpdFontFamily::REGULAR};
    case Font::BodyBold:
      return {NOTOSANS_14_FONT_ID, EpdFontFamily::BOLD};
    case Font::Label:
      return {UI_12_FONT_ID, EpdFontFamily::REGULAR};
    case Font::LabelBold:
      return {UI_12_FONT_ID, EpdFontFamily::BOLD};
    case Font::Code:
      return {UI_10_FONT_ID, EpdFontFamily::REGULAR};
    case Font::CodeBold:
      return {UI_10_FONT_ID, EpdFontFamily::BOLD};
    default:
      return {SMALL_FONT_ID, EpdFontFamily::REGULAR};
  }
}

// GfxRenderer takes NUL-terminated strings: (text, len) copied into a bounded buffer, cut back to
// a character boundary when it is longer.
size_t copyText(char* buf, const char* text, size_t len) {
  if (len > GfxCanvas::MAX_TEXT) {
    len = GfxCanvas::MAX_TEXT;
    while (len > 0 && !agentui::isCharStart(text[len])) --len;
  }
  memcpy(buf, text, len);
  buf[len] = '\0';
  return len;
}

}  // namespace

int GfxCanvas::textWidth(const Font font, const char* text, const size_t len) const {
  if (len == 0) return 0;
  char buf[MAX_TEXT + 1];
  copyText(buf, text, len);
  const Face f = face(font);
  return renderer.getTextWidth(f.id, buf, f.style);
}

int GfxCanvas::lineHeight(const Font font) const { return renderer.getLineHeight(face(font).id); }

int GfxCanvas::ascent(const Font font) const { return renderer.getFontAscenderSize(face(font).id); }

void GfxCanvas::fill(const Box& box, const bool ink) {
  if (!box.empty()) renderer.fillRect(box.x, box.y, box.w, box.h, ink);
}

void GfxCanvas::frame(const Box& box, const int weight, const bool ink) {
  if (!box.empty()) renderer.drawRect(box.x, box.y, box.w, box.h, weight, ink);
}

void GfxCanvas::roundFill(const Box& box, const int radius, const bool ink) {
  if (!box.empty()) renderer.fillRoundedRect(box.x, box.y, box.w, box.h, radius, ink ? Color::Black : Color::White);
}

void GfxCanvas::roundFrame(const Box& box, const int radius, const int weight, const bool ink) {
  if (!box.empty()) renderer.drawRoundedRect(box.x, box.y, box.w, box.h, weight, radius, ink);
}

void GfxCanvas::line(const int x1, const int y1, const int x2, const int y2, const int weight, const bool ink) {
  renderer.drawLine(x1, y1, x2, y2, weight, ink);
}

void GfxCanvas::glyph(const agentglyph::Glyph& g, const int x, const int y, const bool ink) {
  const int rowBytes = (g.size + 7) / 8;
  for (int row = 0; row < g.size; ++row) {
    const uint8_t* bits = g.bits + row * rowBytes;
    for (int col = 0; col < g.size; ++col) {
      if (((bits[col >> 3] >> (7 - (col & 7))) & 1) == 0) renderer.drawPixel(x + col, y + row, ink);
    }
  }
}

void GfxCanvas::text(const Font font, const int x, const int y, const char* text, const size_t len, const bool ink) {
  if (len == 0) return;
  char buf[MAX_TEXT + 1];
  copyText(buf, text, len);
  const Face f = face(font);
  renderer.drawText(f.id, x, y, buf, ink, f.style);
}

void GfxCanvas::hatch(const Box& box, const int pitch) {
  if (pitch <= 0) return;
  // 45 degree lines every `pitch` px, one pixel wide (as agentscreens::drawHatch).
  for (int y = box.y; y < box.y + box.h; ++y) {
    for (int x = box.x + ((pitch - ((y - box.y) % pitch)) % pitch); x < box.x + box.w; x += pitch) {
      renderer.drawPixel(x, y, true);
    }
  }
}
#endif
