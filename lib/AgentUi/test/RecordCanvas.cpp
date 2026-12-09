#include "RecordCanvas.h"

#include <AgentUi/Text.h>

#include <algorithm>
#include <cstdint>

#include "HostMetrics.inc"

using agentui::Box;
using agentui::Font;

namespace {

const char* fontName(const Font f) {
  static const char* const names[] = {"Title", "Body", "BodyBold", "Label", "LabelBold", "Code", "CodeBold", "Tiny"};
  return names[static_cast<int>(f)];
}

RecordCanvas::Op makeOp(const RecordCanvas::Kind kind, const Box& box) {
  RecordCanvas::Op op;
  op.kind = kind;
  op.box = box;
  return op;
}

void jsonString(FILE* out, const std::string& s) {
  fputc('"', out);
  for (const char c : s) {
    const auto u = static_cast<unsigned char>(c);
    if (c == '"' || c == '\\') {
      fputc('\\', out);
      fputc(c, out);
    } else if (u < 0x20) {
      fprintf(out, "\\u%04x", u);
    } else {
      fputc(c, out);
    }
  }
  fputc('"', out);
}

}  // namespace

int RecordCanvas::textWidth(const Font font, const char* text, const size_t len) const {
  const int f = static_cast<int>(font);
  int w = 0;
  for (size_t i = 0; i < len;) {
    const auto c = static_cast<unsigned char>(text[i]);
    if (c >= 32 && c <= 126) {
      w += kHostAdvance[f][c - 32];
      ++i;
      continue;
    }
    // A UTF-8 sequence: the ellipsis has its own width, anything else that of 'o'.
    size_t n = 1;
    while (i + n < len && !agentui::isCharStart(text[i + n])) ++n;
    if (n == 3 && static_cast<unsigned char>(text[i]) == 0xE2 && static_cast<unsigned char>(text[i + 1]) == 0x80 &&
        static_cast<unsigned char>(text[i + 2]) == 0xA6) {
      w += kHostEllipsis[f];
    } else if (c >= 0x20) {
      w += kHostOther[f];
    }
    i += n;
  }
  return w;
}

int RecordCanvas::lineHeight(const Font font) const { return kHostLineHeight[static_cast<int>(font)]; }

int RecordCanvas::ascent(const Font font) const { return kHostAscent[static_cast<int>(font)]; }

void RecordCanvas::fill(const Box& box, const bool ink) {
  Op op = makeOp(Kind::Fill, box);
  op.ink = ink;
  ops_.push_back(op);
}

void RecordCanvas::frame(const Box& box, const int weight, const bool ink) {
  Op op = makeOp(Kind::Frame, box);
  op.weight = weight;
  op.ink = ink;
  ops_.push_back(op);
}

void RecordCanvas::roundFill(const Box& box, const int radius, const bool ink) {
  Op op = makeOp(Kind::RoundFill, box);
  op.radius = radius;
  op.ink = ink;
  ops_.push_back(op);
}

void RecordCanvas::roundFrame(const Box& box, const int radius, const int weight, const bool ink) {
  Op op = makeOp(Kind::RoundFrame, box);
  op.radius = radius;
  op.weight = weight;
  op.ink = ink;
  ops_.push_back(op);
}

void RecordCanvas::line(const int x1, const int y1, const int x2, const int y2, const int weight, const bool ink) {
  const int h = weight / 2;
  const int left = std::min(x1, x2) - h;
  const int top = std::min(y1, y2) - h;
  Op op = makeOp(Kind::Line, Box{left, top, std::max(x1, x2) - left + weight - h, std::max(y1, y2) - top + weight - h});
  op.weight = weight;
  op.ink = ink;
  op.x1 = x1;
  op.y1 = y1;
  op.x2 = x2;
  op.y2 = y2;
  ops_.push_back(op);
}

void RecordCanvas::glyph(const agentglyph::Glyph& g, const int x, const int y, const bool ink) {
  Op op = makeOp(Kind::Glyph, Box{x, y, g.size, g.size});
  op.ink = ink;
  op.glyph = &g;
  ops_.push_back(op);
}

void RecordCanvas::text(const Font font, const int x, const int y, const char* text, const size_t len, const bool ink) {
  Op op = makeOp(Kind::Text, Box{x, y, textWidth(font, text, len), lineHeight(font)});
  op.ink = ink;
  op.font = font;
  op.text.assign(text, len);
  ops_.push_back(op);
}

void RecordCanvas::hatch(const Box& box, const int pitch) {
  Op op = makeOp(Kind::Hatch, box);
  op.weight = pitch;
  ops_.push_back(op);
}

bool RecordCanvas::inside(const Box& box, const size_t from) const {
  for (size_t i = from; i < ops_.size(); ++i) {
    if (!box.encloses(ops_[i].box)) return false;
  }
  return true;
}

Box RecordCanvas::bounds(const size_t from) const {
  if (from >= ops_.size()) return Box{};
  int x0 = ops_[from].box.x, y0 = ops_[from].box.y, x1 = ops_[from].box.right(), y1 = ops_[from].box.bottom();
  for (size_t i = from + 1; i < ops_.size(); ++i) {
    const Box& b = ops_[i].box;
    x0 = std::min(x0, b.x);
    y0 = std::min(y0, b.y);
    x1 = std::max(x1, b.right());
    y1 = std::max(y1, b.bottom());
  }
  return Box{x0, y0, x1 - x0, y1 - y0};
}

std::vector<std::string> RecordCanvas::texts(const size_t from) const {
  std::vector<std::string> out;
  for (size_t i = from; i < ops_.size(); ++i) {
    if (ops_[i].kind == Kind::Text) out.push_back(ops_[i].text);
  }
  return out;
}

void RecordCanvas::writeJson(FILE* out, const int width, const int height) const {
  static const char* const kinds[] = {"fill", "frame", "roundFill", "roundFrame", "line", "glyph", "text", "hatch"};
  fprintf(out, "{\"w\":%d,\"h\":%d,\"ops\":[\n", width, height);
  for (size_t i = 0; i < ops_.size(); ++i) {
    const Op& op = ops_[i];
    fprintf(out, "{\"op\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"ink\":%d", kinds[static_cast<int>(op.kind)],
            op.box.x, op.box.y, op.box.w, op.box.h, op.ink ? 1 : 0);
    switch (op.kind) {
      case Kind::Frame:
        fprintf(out, ",\"weight\":%d", op.weight);
        break;
      case Kind::RoundFill:
        fprintf(out, ",\"radius\":%d", op.radius);
        break;
      case Kind::RoundFrame:
        fprintf(out, ",\"radius\":%d,\"weight\":%d", op.radius, op.weight);
        break;
      case Kind::Line:
        fprintf(out, ",\"x1\":%d,\"y1\":%d,\"x2\":%d,\"y2\":%d,\"weight\":%d", op.x1, op.y1, op.x2, op.y2, op.weight);
        break;
      case Kind::Hatch:
        fprintf(out, ",\"pitch\":%d", op.weight);
        break;
      case Kind::Text:
        fprintf(out, ",\"font\":\"%s\",\"text\":", fontName(op.font));
        jsonString(out, op.text);
        break;
      case Kind::Glyph: {
        const int bytes = (op.glyph->size + 7) / 8 * op.glyph->size;
        fprintf(out, ",\"size\":%d,\"bits\":\"", op.glyph->size);
        for (int b = 0; b < bytes; ++b) fprintf(out, "%02x", op.glyph->bits[b]);
        fputc('"', out);
        break;
      }
      default:
        break;
    }
    fprintf(out, "}%s\n", i + 1 < ops_.size() ? "," : "");
  }
  fprintf(out, "]}\n");
}
