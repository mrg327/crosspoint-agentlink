#if defined(CROSSPOINT_AGENTLINK)
#include "AgentScreens.h"

#include <AgentUi/Deck.h>
#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "MappedInputManager.h"
#include "fontIds.h"

namespace agentscreens {

using agentlink::Session;
using agentlink::Step;

namespace {
// Paints since the last half refresh, shared by every agent screen.
int paintsSinceHalf = 0;
}  // namespace

HalDisplay::RefreshMode nextRefresh() {
  if (++paintsSinceHalf >= SETTINGS.getRefreshFrequency()) {
    paintsSinceHalf = 0;
    return HalDisplay::HALF_REFRESH;
  }
  return HalDisplay::FAST_REFRESH;
}

void present(const GfxRenderer& renderer, const char* screen, const uint32_t drawStartedMs, const bool opening) {
  HalDisplay::RefreshMode mode = nextRefresh();
  if constexpr (OPEN_CLEAN) {
    if (opening && mode != HalDisplay::HALF_REFRESH) {
      paintsSinceHalf = 0;
      mode = HalDisplay::HALF_REFRESH;
    }
  } else {
    (void)opening;
  }
  const uint32_t drawMs = millis() - drawStartedMs;
  LOG_INF("ALINK", "ui %s draw=%u mode=%s", screen, static_cast<unsigned>(drawMs),
          mode == HalDisplay::HALF_REFRESH ? "half" : "fast");
  renderer.displayBuffer(mode);
}

void deckInputs(agentui::DeckInputs& in) {
  const agentlink::Link* link = agentlinksvc::link();
  in.linked = link && link->state() == agentlink::LinkState::Linked;
  if (link) {
    in.host = link->hostName();
    in.privacy = link->privacy();
    in.nowUnix = link->unixNow();
    in.tzOffsetMin = link->tzOffsetMin();
    in.usage = &link->usage();
    in.graph = &link->graph();
  }
  const agentlink::Transport t = agentlinksvc::transport();
  in.linkMark = t == agentlink::Transport::Usb   ? agentui::LinkMark::Usb
                : t == agentlink::Transport::Ble ? agentui::LinkMark::Ble
                                                 : agentui::LinkMark::None;
  in.nowMs = millis();
  // Quarters, as the rail draws them.
  in.battery = static_cast<int8_t>((std::min<int>(powerManager.getBatteryPercentage(), 100) + 12) / 25);
  in.searching = tr(STR_AGENTS_SEARCHING);
  in.windowLabel[0] = tr(STR_AGENTS_WINDOW_5H);
  in.windowLabel[1] = tr(STR_AGENTS_WINDOW_WEEK);
}

Box screenArea(const GfxRenderer& renderer) {
  int top = 0, right = 0, bottom = 0, left = 0;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  return Box{left, top, renderer.getScreenWidth() - left - right, renderer.getScreenHeight() - top - bottom};
}

void drawGlyph(const GfxRenderer& renderer, const agentglyph::Glyph& g, const int x, const int y, const bool black) {
  const int rowBytes = (g.size + 7) / 8;
  for (int row = 0; row < g.size; ++row) {
    const uint8_t* line = g.bits + row * rowBytes;
    for (int col = 0; col < g.size; ++col) {
      if (((line[col >> 3] >> (7 - (col & 7))) & 1) == 0) renderer.drawPixel(x + col, y + row, black);
    }
  }
}

Box drawHeader(const GfxRenderer& renderer, const char* title, const agentglyph::Glyph* right) {
  const Box area = screenArea(renderer);
  const Box back{area.x + 4, area.y, 56, HEADER_H};
  drawGlyph(renderer, agentglyph::back28, back.x + (back.w - 28) / 2, area.y + (HEADER_H - 28) / 2);
  int titleRight = area.x + area.w - 16;
  if (right) {
    titleRight -= right->size + 12;
    drawGlyph(renderer, *right, area.x + area.w - 16 - right->size, area.y + (HEADER_H - right->size) / 2);
  }
  // Battery: an outline with a nub, filled in quarters (so it changes rarely).
  {
    constexpr int bw = 26, bh = 14;
    const int bx = titleRight - bw - 4;
    const int by = area.y + (HEADER_H - bh) / 2;
    renderer.drawRect(bx, by, bw, bh, 2, true);
    renderer.fillRect(bx + bw, by + 4, 3, bh - 8, true);
    const int quarters = (std::min<int>(powerManager.getBatteryPercentage(), 100) + 12) / 25;
    if (quarters > 0) renderer.fillRect(bx + 4, by + 4, (bw - 8) * quarters / 4, bh - 8, true);
    titleRight = bx - 12;
  }
  const int titleX = back.x + back.w + 4;
  const int lineH = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const std::string t = renderer.truncatedText(NOTOSANS_18_FONT_ID, title, titleRight - titleX, EpdFontFamily::BOLD);
  renderer.drawText(NOTOSANS_18_FONT_ID, titleX, area.y + (HEADER_H - lineH) / 2, t.c_str(), true, EpdFontFamily::BOLD);
  renderer.fillRect(area.x, area.y + HEADER_H - 2, area.w, 2, true);
  return back;
}

bool wentBack(const MappedInputManager& input, const Box& backBox) {
  if (input.wasReleased(MappedInputManager::Button::Back)) return true;
  if (!input.hasTouch()) return false;
  if (input.wasBackGesture()) return true;
  int x = 0, y = 0;
  return input.wasScreenTapped(x, y) && backBox.contains(x, y);
}

void formatAge(char* out, const size_t cap, const uint32_t nowUnix, const uint32_t thenUnix) {
  if (cap == 0) return;
  out[0] = '\0';
  if (nowUnix == 0 || thenUnix == 0) return;
  const uint32_t s = nowUnix > thenUnix ? nowUnix - thenUnix : 0;
  if (s < 60) {
    snprintf(out, cap, "now");
  } else if (s < 3600) {
    snprintf(out, cap, "%um", static_cast<unsigned>(s / 60));
  } else if (s < 86400) {
    snprintf(out, cap, "%uh", static_cast<unsigned>(s / 3600));
  } else {
    snprintf(out, cap, "%ud", static_cast<unsigned>(s / 86400));
  }
}

const agentglyph::Glyph& stateGlyph(const Session& s, const bool waiting, const bool large) {
  using namespace agentglyph;
  if (waiting || s.state == AL_SESS_STATE_INPUT) return large ? wait44 : wait52;
  switch (s.state) {
    case AL_SESS_STATE_ERROR:
      return large ? error44 : error52;
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_START:
      return large ? work44 : work52;
    case AL_SESS_STATE_DONE:
      return large ? done44 : done52;
    default:
      return large ? idle44 : idle52;
  }
}

const agentglyph::Glyph& stepGlyph(const Step step, const bool small) {
  using namespace agentglyph;
  switch (step) {
    case Step::Edit:
      return small ? edit36 : edit48;
    case Step::Run:
      return small ? run36 : run48;
    case Step::Read:
      return small ? read36 : read48;
    case Step::Search:
      return small ? search36 : search48;
    case Step::Web:
      return small ? web36 : web48;
    default:
      return small ? other36 : other48;
  }
}

std::vector<std::string> wrapLines(const GfxRenderer& renderer, const int fontId, const std::string& text,
                                   const int width, const int maxLines) {
  std::vector<std::string> lines;
  size_t start = 0;
  while (start <= text.size() && static_cast<int>(lines.size()) < maxLines) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string para = text.substr(start, end - start);
    if (para.empty()) {
      lines.emplace_back();
    } else {
      for (auto& l : renderer.wrappedText(fontId, para.c_str(), width, maxLines - static_cast<int>(lines.size()))) {
        lines.push_back(std::move(l));
      }
    }
    start = end + 1;
  }
  return lines;
}

bool canType(const agentlink::Link& link, const uint32_t sid) {
  if (!link.keysOffered() || link.state() != agentlink::LinkState::Linked) return false;
  const agentlink::Model& m = link.model();
  if (m.attentionForSession(sid)) return false;
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    const Session& s = m.session(i);
    if (s.sid == sid) return s.state != AL_SESS_STATE_INPUT && s.state != AL_SESS_STATE_ENDED;
  }
  return false;
}

void drawPageDots(const GfxRenderer& renderer, const int page, const int pages, const int y) {
  if (pages <= 1) return;
  const Box area = screenArea(renderer);
  if (pages > MAX_DOTS) {
    char text[16];
    snprintf(text, sizeof(text), "%d / %d", page + 1, pages);
    renderer.drawCenteredText(UI_12_FONT_ID, y - renderer.getLineHeight(UI_12_FONT_ID) / 2, text);
    return;
  }
  constexpr int d = 12, gap = 10;
  const int w = pages * d + (pages - 1) * gap;
  int x = area.x + (area.w - w) / 2;
  for (int i = 0; i < pages; ++i, x += d + gap) {
    if (i == page) {
      renderer.fillRoundedRect(x, y - d / 2, d, d, d / 2, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y - d / 2, d, d, 2, d / 2, true);
    }
  }
}

std::string middleCut(const GfxRenderer& renderer, const int fontId, const char* text, const int maxWidth,
                      const bool bold, const bool keepEnd) {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const std::string all(text);
  if (renderer.getTextWidth(fontId, text, style) <= maxWidth) return all;
  // Character starts, so a cut never splits a UTF-8 sequence.
  std::vector<size_t> starts;
  for (size_t i = 0; i < all.size(); ++i) {
    if ((static_cast<uint8_t>(all[i]) & 0xC0) != 0x80) starts.push_back(i);
  }
  const size_t n = starts.size();
  for (size_t keep = n > 1 ? n - 1 : 0; keep > 0; --keep) {
    const size_t head = keepEnd ? std::max<size_t>(1, keep / 3) : (keep + 1) / 2;
    const size_t tail = keep - head;
    std::string out = all.substr(0, starts[head]) + "\xE2\x80\xA6" + (tail ? all.substr(starts[n - tail]) : "");
    if (renderer.getTextWidth(fontId, out.c_str(), style) <= maxWidth) return out;
  }
  return "\xE2\x80\xA6";
}

bool isClaude(const Session* s) { return s && s->agent == AL_AGENT_CLAUDE; }

void drawHatch(const GfxRenderer& renderer, const Box& box) {
  // 45° lines every 8 px, one pixel wide.
  for (int y = box.y; y < box.y + box.h; ++y) {
    for (int x = box.x + ((8 - ((y - box.y) & 7)) & 7); x < box.x + box.w; x += 8) renderer.drawPixel(x, y, true);
  }
}

void drawSideTabs(const GfxRenderer& renderer) {
  const Box area = screenArea(renderer);
  const int y = area.y + area.h * 380 / 800;
  renderer.fillRoundedRect(area.x, y, 10, 64, 5, false, true, false, true, Color::Black);
  renderer.fillRoundedRect(area.x + area.w - 10, y, 10, 64, 5, true, false, true, false, Color::Black);
}

}  // namespace agentscreens
#endif
