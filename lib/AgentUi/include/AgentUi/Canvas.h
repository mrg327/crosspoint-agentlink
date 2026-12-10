#pragma once

#include <cstddef>
#include <cstdint>

#include "Box.h"

namespace agentglyph {
struct Glyph;
}

namespace agentui {

// The three type sizes (REFINE.md 3.2), each in two weights: Read (Noto Sans 14) for what is read,
// Label (Ubuntu Sans 12) for the UI's own voice, Fine (Ubuntu Sans 10) for commands, code and second
// lines. The panel maps them to its built-in fonts (GfxCanvas), the PC to the same TTFs at the same
// pixel sizes (RecordCanvas, tools/preview.py).
enum class Font : uint8_t { Read, ReadBold, Label, LabelBold, Fine, FineBold };
constexpr int FONT_COUNT = 6;

// Screens draw through this and nothing else.
class Canvas {
 public:
  virtual ~Canvas() = default;
  virtual int textWidth(Font font, const char* text, size_t len) const = 0;
  virtual int lineHeight(Font font) const = 0;
  virtual int ascent(Font font) const = 0;
  virtual void fill(const Box& box, bool ink = true) = 0;
  virtual void frame(const Box& box, int weight, bool ink = true) = 0;
  virtual void roundFill(const Box& box, int radius, bool ink = true) = 0;
  virtual void roundFrame(const Box& box, int radius, int weight, bool ink = true) = 0;
  virtual void line(int x1, int y1, int x2, int y2, int weight, bool ink = true) = 0;
  virtual void glyph(const agentglyph::Glyph& glyph, int x, int y, bool ink = true) = 0;
  // y is the top of the line box, as GfxRenderer::drawText takes it.
  virtual void text(Font font, int x, int y, const char* text, size_t len, bool ink = true) = 0;
  virtual void hatch(const Box& box, int pitch = 8) = 0;
};

}  // namespace agentui
