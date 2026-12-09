#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentUi/Box.h>
#include <AgentUi/Canvas.h>

class GfxRenderer;

// The one agentui::Canvas on the panel (PLAN 9.2): maps the eight type roles to the built-in fonts
// and draws through GfxRenderer. Use it on the render task or under the RenderLock only, metrics
// included.
class GfxCanvas final : public agentui::Canvas {
 public:
  explicit GfxCanvas(const GfxRenderer& renderer) : renderer(renderer) {}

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

  // The longest text drawn or measured in one call, in bytes; longer ones are cut there.
  static constexpr size_t MAX_TEXT = 191;

 private:
  const GfxRenderer& renderer;
};
#endif
