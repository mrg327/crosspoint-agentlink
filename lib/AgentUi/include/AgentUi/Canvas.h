#pragma once

#include <cstddef>
#include <cstdint>

#include "Box.h"

namespace agentglyph {
struct Glyph;
}

namespace agentui {

// The eight type roles (PLAN 6.2). The panel maps them to its built-in fonts (GfxCanvas), the PC to
// the same TTFs at the same pixel sizes (RecordCanvas, tools/preview.py). The second pass
// (REFINE.md 3.2) uses three sizes: Read (Body), Label and Fine (Code); Read and Fine are other names
// for the same values, so the metrics do not move. Title and Tiny are for the older screens.
enum class Font : uint8_t {
  Title,
  Body,
  BodyBold,
  Label,
  LabelBold,
  Code,
  CodeBold,
  Tiny,
  Read = Body,
  ReadBold = BodyBold,
  Fine = Code,
  FineBold = CodeBold,
};
constexpr int FONT_COUNT = 8;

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
