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
constexpr int DONE_BORDER = 3;
constexpr int TAP_SLOP = 16;
constexpr int SWIPE_SLOP = 56;

// What the page shows: the request banner for `rid`, the done banner for session `sid`, a dot, or
// nothing. Written on the main loop under the render lock, read by draw().
enum class Kind : uint8_t { None, Request, Done, Error };
struct Shown {
  Kind kind = Kind::None;
  uint32_t rid = 0;       // Request
  uint32_t finished = 0;  // Done / Error: Session::finished
  uint32_t sid = 0;
  bool dot = false;
  char repo[33] = {};
};
Shown shown;
uint32_t shownKey = 0;

// Requests the user swiped away; they keep only the dot.
uint32_t dismissed[agentlink::MAX_ATTENTIONS] = {};
// Finishes the user tapped or swiped away (Session::finished): gone at once, before the ack's seen
// comes back, and for good if it never does (link lost).
uint32_t hiddenDone[agentlink::MAX_SESSIONS] = {};

bool isDismissed(const uint32_t rid) {
  for (const uint32_t d : dismissed) {
    if (d == rid) return true;
  }
  return false;
}

bool isHiddenDone(const uint32_t finished) {
  for (const uint32_t h : hiddenDone) {
    if (h == finished) return true;
  }
  return false;
}

void hideDone(const uint32_t finished, const uint32_t sid) {
  for (uint32_t& h : hiddenDone) {
    if (h == 0) {
      h = finished;
      break;
    }
  }
  // Seen everywhere: the watch and the other screens drop it too.
  if (agentlink::Link* link = agentlinksvc::link()) link->ack(sid);
}

Box bannerBox(const GfxRenderer& renderer) {
  const Box area = agentscreens::screenArea(renderer);
  return Box{area.x + 12, area.y + 8, area.w - 24, BANNER_H};
}

// A finish that wants the done banner: entered done / error while this link was up, not at its
// terminal (hush), not yet seen on any device, and not swiped away here.
bool wantsDoneBanner(const agentlink::Session& s) {
  return s.finished != 0 && agentlink::isFinished(s.state) && !s.seen && !s.hush && !isHiddenDone(s.finished);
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
    t.kind = Kind::Request;
    t.rid = a.rid;
    t.sid = a.sid;
    for (size_t s = 0; s < m.sessionCount(); ++s) {
      if (m.session(s).sid == a.sid) snprintf(t.repo, sizeof(t.repo), "%s", m.session(s).repo);
    }
    if (!t.repo[0]) snprintf(t.repo, sizeof(t.repo), "%s", a.title);
  }
  // A waiting request takes the slot; else the most recent finish nobody has seen. No delay: a
  // turn that ends in front of its terminal says so on the same delta (hush).
  if (t.kind == Kind::None) {
    for (size_t i = 0; i < m.sessionCount(); ++i) {
      const agentlink::Session& s = m.session(i);
      if (!wantsDoneBanner(s) || s.finished <= t.finished) continue;
      t.kind = s.state == AL_SESS_STATE_ERROR ? Kind::Error : Kind::Done;
      t.finished = s.finished;
      t.sid = s.sid;
      snprintf(t.repo, sizeof(t.repo), "%s", s.repo);
    }
  }
  if (t.kind != Kind::None) t.dot = false;  // the dot's corner is under the banner
  // Forget dismissals of requests that are gone, and hidden finishes no session holds any more.
  for (uint32_t& d : dismissed) {
    if (d && !m.attentionFor(d)) d = 0;
  }
  for (uint32_t& h : hiddenDone) {
    if (!h) continue;
    bool held = false;
    for (size_t i = 0; i < m.sessionCount(); ++i) held = held || m.session(i).finished == h;
    if (!held) h = 0;
  }
  return t;
}

uint32_t keyOf(const Shown& s) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(s.kind));
  h.add(s.rid);
  h.add(s.finished);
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
  LOG_INF("ALINK", "banner: kind %u rid %u sid %u dot %d", static_cast<unsigned>(t.kind), static_cast<unsigned>(t.rid),
          static_cast<unsigned>(t.sid), t.dot ? 1 : 0);
  return true;
}

void draw(const GfxRenderer& renderer) {
  if (shown.kind != Kind::None) {
    // Request: black, the "needs you" disc in white. Done / error: white inside a black border, the
    // state's glyph in black, so the two never read alike.
    const bool request = shown.kind == Kind::Request;
    const Box b = bannerBox(renderer);
    if (request) {
      renderer.fillRoundedRect(b.x, b.y, b.w, b.h, 10, Color::Black);
    } else {
      renderer.fillRoundedRect(b.x, b.y, b.w, b.h, 10, Color::White);
      renderer.drawRoundedRect(b.x, b.y, b.w, b.h, DONE_BORDER, 10, true);
    }
    const agentglyph::Glyph& glyph = request                     ? agentglyph::wait32
                                     : shown.kind == Kind::Error ? agentglyph::error32
                                                                 : agentglyph::done32;
    const int gx = b.x + 14;
    agentscreens::drawGlyph(renderer, glyph, gx, b.y + (b.h - 32) / 2, !request);
    const int nx = b.x + b.w - 14 - 24;
    agentscreens::drawGlyph(renderer, agentglyph::next24, nx, b.y + (b.h - 24) / 2, !request);
    const int tx = gx + 32 + 14;
    const int lineH = renderer.getLineHeight(NOTOSANS_16_FONT_ID);
    const std::string name = agentscreens::middleCut(renderer, NOTOSANS_16_FONT_ID, shown.repo, nx - 12 - tx, true);
    renderer.drawText(NOTOSANS_16_FONT_ID, tx, b.y + (b.h - lineH) / 2, name.c_str(), !request, EpdFontFamily::BOLD);
  } else if (shown.dot) {
    const Box area = agentscreens::screenArea(renderer);
    renderer.fillRoundedRect(area.x + area.w - DOT - 10, area.y + 10, DOT, DOT, DOT / 2, Color::Black);
  }
}

Touch touch(const GfxRenderer& renderer, const MappedInputManager& input, uint32_t& sid) {
  if (shown.kind == Kind::None || !input.hasTouch()) return Touch::None;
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
    if (shown.kind == Kind::Request) {
      for (uint32_t& d : dismissed) {
        if (d == 0) {
          d = shown.rid;
          break;
        }
      }
    } else {
      hideDone(shown.finished, shown.sid);  // no dot: nothing waits
    }
    return Touch::Dismissed;
  }
  int x = 0, y = 0;
  if (input.wasScreenTapped(x, y) && b.contains(x, y)) {
    sid = shown.sid;
    if (shown.kind == Kind::Request) return Touch::Open;
    hideDone(shown.finished, shown.sid);
    return Touch::OpenMessage;
  }
  return Touch::None;
}

}  // namespace agentbanner
#endif
