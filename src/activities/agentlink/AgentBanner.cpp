#if defined(CROSSPOINT_AGENTLINK)
#include "AgentBanner.h"

#include <AgentLink/Link.h>
#include <AgentLink/Repaint.h>
#include <Arduino.h>
#include <GfxRenderer.h>
#include <Logging.h>

#include <cstring>

#include "AgentScreens.h"
#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "agentlink/AgentLinkService.h"
#include "fontIds.h"

namespace agentbanner {
namespace {

using agentscreens::Box;

constexpr uint32_t DELAY_MS = 2000;  // the daemon's terminal window
constexpr int BANNER_H = 56;
constexpr int DOT = 14;
constexpr int TAP_SLOP = 16;
constexpr int SWIPE_SLOP = 56;

// What the page shows: a banner for `rid`, a dot, or nothing. Written on the main loop under the
// render lock, read by draw().
struct Shown {
  uint32_t rid = 0;  // banner; 0 = none
  uint32_t sid = 0;
  bool dot = false;
  char repo[33] = {};
};
Shown shown;
uint32_t shownKey = 0;

// Requests the user swiped away; they keep only the dot.
uint32_t dismissed[agentlink::MAX_ATTENTIONS] = {};

bool isDismissed(const uint32_t rid) {
  for (const uint32_t d : dismissed) {
    if (d == rid) return true;
  }
  return false;
}

Box bannerBox(const GfxRenderer& renderer) {
  const Box area = agentscreens::screenArea(renderer);
  return Box{area.x + 12, area.y + 8, area.w - 24, BANNER_H};
}

Shown target() {
  Shown t;
  const agentlink::Link* link = agentlinksvc::link();
  if (!link || link->state() != agentlink::LinkState::Linked) return t;
  const agentlink::Model& m = link->model();
  const uint32_t now = millis();
  for (size_t i = 0; i < m.attentionCount(); ++i) {
    const agentlink::Attention& a = m.attention(i);
    if (now - a.arrivedMs < DELAY_MS) continue;  // may still be answered at the terminal
    if (isDismissed(a.rid)) {
      t.dot = true;
      continue;
    }
    if (t.rid != 0) continue;
    t.rid = a.rid;
    t.sid = a.sid;
    for (size_t s = 0; s < m.sessionCount(); ++s) {
      if (m.session(s).sid == a.sid) snprintf(t.repo, sizeof(t.repo), "%s", m.session(s).repo);
    }
    if (!t.repo[0]) snprintf(t.repo, sizeof(t.repo), "%s", a.title);
  }
  if (t.rid) t.dot = false;  // the banner says it already
  // Forget dismissals of requests that are gone.
  for (uint32_t& d : dismissed) {
    if (d && !m.attentionFor(d)) d = 0;
  }
  return t;
}

uint32_t keyOf(const Shown& s) {
  agentlink::Fnv h;
  h.add(s.rid);
  h.byte(s.dot ? 1 : 0);
  h.add(s.repo);
  return h.value();
}

}  // namespace

bool poll() {
  const Shown t = target();
  const uint32_t key = keyOf(t);
  if (key == shownKey) return false;
  {
    RenderLock lock;
    shown = t;
  }
  shownKey = key;
  LOG_INF("ALINK", "banner: rid %u dot %d", static_cast<unsigned>(t.rid), t.dot ? 1 : 0);
  return true;
}

void draw(const GfxRenderer& renderer) {
  if (shown.rid) {
    const Box b = bannerBox(renderer);
    renderer.fillRoundedRect(b.x, b.y, b.w, b.h, 10, Color::Black);
    const int gx = b.x + 14;
    agentscreens::drawGlyph(renderer, agentglyph::wait32, gx, b.y + (b.h - 32) / 2, false);
    const int nx = b.x + b.w - 14 - 24;
    agentscreens::drawGlyph(renderer, agentglyph::next24, nx, b.y + (b.h - 24) / 2, false);
    const int tx = gx + 32 + 14;
    const int lineH = renderer.getLineHeight(NOTOSANS_16_FONT_ID);
    const std::string name = agentscreens::middleCut(renderer, NOTOSANS_16_FONT_ID, shown.repo, nx - 12 - tx, true);
    renderer.drawText(NOTOSANS_16_FONT_ID, tx, b.y + (b.h - lineH) / 2, name.c_str(), false, EpdFontFamily::BOLD);
  } else if (shown.dot) {
    const Box area = agentscreens::screenArea(renderer);
    renderer.fillRoundedRect(area.x + area.w - DOT - 10, area.y + 10, DOT, DOT, DOT / 2, Color::Black);
  }
}

Touch touch(const GfxRenderer& renderer, const MappedInputManager& input, uint32_t& sid) {
  if (!shown.rid || !input.hasTouch()) return Touch::None;
  // Touch boxes larger than the drawn banner: a finger aimed at a 56 px strip lands a little low,
  // and a swipe meant for it would otherwise turn the page. While the banner shows, a sideways
  // swipe that starts anywhere in the top band (to SWIPE_SLOP below it) hides it.
  const Box drawn = bannerBox(renderer);
  const Box area = agentscreens::screenArea(renderer);
  const Box band{area.x, area.y, area.w, drawn.y + drawn.h + SWIPE_SLOP - area.y};
  const Box b{drawn.x - TAP_SLOP, area.y, drawn.w + 2 * TAP_SLOP, drawn.y + drawn.h + TAP_SLOP - area.y};
  int sx = 0, sy = 0;
  const auto swipe = input.wasSwipe(&sx, &sy);
  if ((swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Right) &&
      band.contains(sx, sy)) {
    for (uint32_t& d : dismissed) {
      if (d == 0) {
        d = shown.rid;
        break;
      }
    }
    return Touch::Dismissed;
  }
  int x = 0, y = 0;
  if (input.wasScreenTapped(x, y) && b.contains(x, y)) {
    sid = shown.sid;
    return Touch::Open;
  }
  return Touch::None;
}

}  // namespace agentbanner
#endif
