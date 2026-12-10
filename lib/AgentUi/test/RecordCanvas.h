#pragma once

#include <AgentUi/Canvas.h>
#include <AgentUi/Glyphs.h>

#include <cstdio>
#include <string>
#include <vector>

// The host's canvas: records every call, measures text with the widths in HostMetrics.inc (the
// repo's TTFs at the firmware's sizes), and writes the calls as JSON for tools/preview.py.
class RecordCanvas final : public agentui::Canvas {
 public:
  enum class Kind { Fill, Frame, RoundFill, RoundFrame, Line, Glyph, Text, Hatch };
  struct Op {
    Kind kind = Kind::Fill;
    agentui::Box box;  // the area the call may touch
    int weight = 0;
    int radius = 0;
    bool ink = true;
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;  // a line's ends
    agentui::Font font = agentui::Font::Read;
    std::string text;
    const agentglyph::Glyph* glyph = nullptr;
  };

  int textWidth(agentui::Font font, const char* text, size_t len) const override;
  int lineHeight(agentui::Font font) const override;
  int ascent(agentui::Font font) const override;
  void fill(const agentui::Box& box, bool ink) override;
  void frame(const agentui::Box& box, int weight, bool ink) override;
  void roundFill(const agentui::Box& box, int radius, bool ink) override;
  void roundFrame(const agentui::Box& box, int radius, int weight, bool ink) override;
  void line(int x1, int y1, int x2, int y2, int weight, bool ink) override;
  void glyph(const agentglyph::Glyph& glyph, int x, int y, bool ink) override;
  void text(agentui::Font font, int x, int y, const char* text, size_t len, bool ink) override;
  void hatch(const agentui::Box& box, int pitch) override;

  const std::vector<Op>& ops() const { return ops_; }
  size_t mark() const { return ops_.size(); }
  // Every call from `from` on lies inside `box`.
  bool inside(const agentui::Box& box, size_t from = 0) const;
  // The union of the areas of the calls from `from` on (empty when none).
  agentui::Box bounds(size_t from = 0) const;
  // The texts drawn, in order.
  std::vector<std::string> texts(size_t from = 0) const;

  // The calls as JSON: {"w":480,"h":800,"ops":[...]}.
  void writeJson(FILE* out, int width, int height) const;

 private:
  std::vector<Op> ops_;
};
