#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <CrossPointSettings.h>
#include <HalHaptics.h>

#include <cstdint>

#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "agentlink/AgentGlow.h"

// A press on a button that may need a hold (docs/agentlink/overhaul/PLAN.md 5, "A hold is armed,
// then released"): the finger (or the Confirm key) goes down on the button and nothing is painted;
// once the hold time is reached the hold is armed (cue: armedCue()); lifting on the button ends it,
// and the caller sends the command with heldMs(). A finger that slid off ends it with onTarget()
// false, and nothing is sent. A tap is a hold of 0 ms that never arms. Shared by the agent screens
// (Review, the request screen). A finger that moves more than a tap's slop (kSlopPx, the SDK's
// TOUCH_TAP_SLOP_PX) is a swipe, not a press: it stays off target until it lifts, even when it ends on
// the button, so a swipe across a full-width option row never picks it (usertest 2).
class AgentHold {
 public:
  static constexpr int kSlopPx = 28;

  enum class Event : uint8_t {
    None,
    Down,   // a press began on button target()
    Armed,  // the hold time is reached with the finger (or key) still on it
    Up,     // the press ended: act on target() when onTarget(), with heldMs()
  };

  // Touch, once per loop. `hit(x, y)` gives the button under a point (-1: none) and `holdOf(i)` the
  // hold button i needs in ms (0: a tap).
  template <typename Hit, typename HoldOf>
  Event pollTouch(const MappedInputManager& in, Hit hit, HoldOf holdOf, const unsigned long now) {
    if (!in.hasTouch() || byKey) return Event::None;
    int x = 0, y = 0;
    if (!down) {
      if (!in.wasScreenTouchPressed(x, y)) return Event::None;
      const int i = hit(x, y);
      if (i < 0) return Event::None;
      begin(i, holdOf(i), false, now);
      downX = x;
      downY = y;
      return Event::Down;
    }
    if (in.isScreenTouchHeld(x, y)) {
      const int dx = x - downX, dy = y - downY;
      if (dx * dx + dy * dy > kSlopPx * kSlopPx) moved = true;
      on = !moved && hit(x, y) == tgt;
    }
    if (in.wasScreenTouchReleased()) {
      // A flick can lift before a held sample passes the slop: the SDK's swipe decode catches it.
      if (in.wasSwipe() != MappedInputManager::SwipeDir::None) moved = true;
      if (moved) on = false;
      return end(now);
    }
    return arm(now);
  }

  // The Confirm key on button boards, once per loop: a press holds button `index` (-1: none), which
  // needs `holdMs`.
  Event pollKey(const MappedInputManager& in, const int index, const uint32_t holdMs, const unsigned long now) {
    if (down && !byKey) return Event::None;
    if (!down) {
      if (index < 0 || !in.wasPressed(MappedInputManager::Button::Confirm)) return Event::None;
      begin(index, holdMs, true, now);
      return Event::Down;
    }
    on = in.isPressed(MappedInputManager::Button::Confirm) || in.wasReleased(MappedInputManager::Button::Confirm);
    if (in.wasReleased(MappedInputManager::Button::Confirm)) return end(now);
    return arm(now);
  }

  // A finger or the key is down on a button (nothing else should navigate).
  bool active() const { return down; }
  bool armed() const { return isArmed; }
  bool byConfirm() const { return byKey; }
  int target() const { return tgt; }
  // After Up: whether it ended on its button, and how long it was held.
  bool onTarget() const { return on; }
  uint32_t heldMs() const { return held; }
  void cancel() {
    down = false;
    isArmed = false;
    byKey = false;
    tgt = -1;
  }

  // The armed cue. True when it buzzed (a board with a vibration motor, vibration on); false asks the
  // caller to repaint the button inverted instead (one refresh), and the frontlight ticks once
  // (agentglow, when the glow is on).
  static bool armedCue() {
#if FREEINK_CAP_HAPTIC && !CROSSPOINT_EMULATED
    if (SETTINGS.vibration != CrossPointSettings::VIBRATION_OFF) {
      haptic_feedback::touchAction(true);
      return true;
    }
#endif
    agentglow::holdArmed();
    return false;
  }

 private:
  void begin(const int index, const uint32_t holdMs, const bool key, const unsigned long now) {
    down = true;
    byKey = key;
    on = true;
    isArmed = false;
    tgt = index;
    moved = false;
    need = holdMs;
    start = now;
    held = 0;
  }
  Event end(const unsigned long now) {
    held = static_cast<uint32_t>(now - start);
    down = false;
    isArmed = false;
    byKey = false;
    return Event::Up;
  }
  Event arm(const unsigned long now) {
    if (need == 0 || isArmed || !on || now - start < need) return Event::None;
    isArmed = true;
    return Event::Armed;
  }

  bool down = false;
  bool byKey = false;
  bool on = false;
  bool isArmed = false;
  bool moved = false;  // went past kSlopPx since Down: a swipe, never a press
  int downX = 0, downY = 0;
  int tgt = -1;
  uint32_t need = 0;
  uint32_t held = 0;
  unsigned long start = 0;
};
#endif
