#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

// What an e-ink screen draws, as a hash, and when it may repaint.
namespace agentlink {

// 32-bit FNV-1a. No heap; strings are hashed with their terminator so "ab"+"c" differs from "a"+"bc".
class Fnv {
 public:
  void add(const void* data, const size_t len) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < len; ++i) byte(p[i]);
  }
  void add(const char* s) {
    if (s) {
      for (; *s; ++s) byte(static_cast<uint8_t>(*s));
    }
    byte(0);
  }
  void add(const uint32_t v) {
    for (int i = 0; i < 4; ++i) byte(static_cast<uint8_t>(v >> (8 * i)));
  }
  void byte(const uint8_t b) {
    h ^= b;
    h *= 0x01000193u;
  }
  uint32_t value() const { return h; }

 private:
  uint32_t h = 0x811C9DC5u;
};

// Panel health first: only urgent content (requests, link state) repaints on its own. Cosmetic
// changes (state glyphs, summaries, order) never do; they show with the next urgent or
// button-driven repaint.
// Floor between two repaints even for urgent content, so a burst (or a link that flaps while the
// daemon restarts) costs one refresh.
constexpr uint32_t URGENT_REPAINT_MS = 3000;
// Floor between two repaints for cosmetic changes, for a screen that lets them repaint (the Deck in
// Desk mode, on a USB host: PLAN 7.11). Five minutes: at most 12 refreshes an hour on a reader left
// on the cable all day (audit P1-2), with ages hashed in steps to match (agentui::deskHash).
constexpr uint32_t COSMETIC_REPAINT_MS = 300000;

// Decides when a screen repaints from two hashes of what it would draw now: `urgent` covers the
// content that must show at once, `all` everything drawn (urgent included).
class RepaintGate {
 public:
  bool due(const uint32_t urgent, const uint32_t all, const uint32_t nowMs) const {
    if (!shown) return true;
    const uint32_t since = nowMs - shownAt;
    if (urgent != shownUrgent && since >= URGENT_REPAINT_MS) return true;
    // Cosmetic-only changes wait for the next urgent or button repaint, unless the screen lets
    // them repaint on their own floor.
    return cosmetic && all != shownAll && since >= COSMETIC_REPAINT_MS;
  }
  // Cosmetic changes repaint by themselves too, at most every COSMETIC_REPAINT_MS (off by default).
  void setCosmetic(const bool on) { cosmetic = on; }
  bool cosmeticOn() const { return cosmetic; }
  // The screen now draws this content (a repaint was requested for it).
  void show(const uint32_t urgent, const uint32_t all, const uint32_t nowMs) {
    shown = true;
    shownUrgent = urgent;
    shownAll = all;
    shownAt = nowMs;
  }

 private:
  bool shown = false;
  bool cosmetic = false;
  uint32_t shownUrgent = 0;
  uint32_t shownAll = 0;
  uint32_t shownAt = 0;
};

// Answers a tap can reach stay dead until the panel shows them, and a moment more (audit P0-2,
// P0-3): e-ink shows a paint about half a second after it is asked for, and a second tap aimed at
// the old picture must not land on a button that is not drawn yet.
constexpr uint32_t TOUCH_SETTLE_MS = 500;

// The loop task arms the guard when it asks for a paint that moves or reveals answers; the render
// task says which arm it drew and when that paint was on the panel. Answers are live once the
// latest arm is shown and TOUCH_SETTLE_MS passed. A paint that began before the arm does not count.
class TouchGuard {
 public:
  // Loop task: before requestUpdate() for the paint that shows the new answers.
  void arm() { armedSeq.fetch_add(1); }
  // Render task: at the start of a paint (under the render lock).
  uint32_t drawing() const { return armedSeq.load(); }
  // Render task: the paint that began with `seq` is on the panel.
  void shown(const uint32_t seq, const uint32_t nowMs) {
    if (seq != armedSeq.load()) return;
    shownAt.store(nowMs);
    shownSeq.store(seq);
  }
  bool live(const uint32_t nowMs) const {
    return shownSeq.load() == armedSeq.load() && nowMs - shownAt.load() >= TOUCH_SETTLE_MS;
  }

 private:
  std::atomic<uint32_t> armedSeq{0};
  std::atomic<uint32_t> shownSeq{0};
  std::atomic<uint32_t> shownAt{0};
};

// Whether a touch sample may act on the board laid out now (`boardNow`, a hash of every answer's
// box and meaning). A press that starts needs that board on the panel (`boardShown`) and settled
// (`live`, the TouchGuard). A held sample of a press that began on a live board (`pressBoard`, the
// board at its Down) needs only that board still laid out: a paint during the hold (its own armed
// mark, when no motor buzzes) restarts the settle wait, and the button must not leave from under
// the finger then, or the release sends nothing (bench: a typed form's Send held 1.3-2 s). A board
// that changed under the hold still takes the button away.
inline bool touchCounts(const bool held, const uint32_t pressBoard, const uint32_t boardNow, const uint32_t boardShown,
                        const bool live) {
  if (held) return boardNow == pressBoard;
  return boardNow == boardShown && live;
}

// The agent screens' clean refreshes (PLAN 6.5, audit P1-6): a half refresh when the panel has had
// `every` - 1 fast ones since its last half or full refresh (counted across the book and the agent
// screens), when the frame on it was up HELD_CLEAN_MS or longer (the ghost of a long-held frame
// shows most after it), or when `asked` (Desk mode ended, the link came back).
constexpr uint32_t HELD_CLEAN_MS = 600000;
inline bool wantClean(const uint32_t fastSinceClean, const int every, const uint32_t heldMs, const bool asked) {
  return asked || (every > 0 && fastSinceClean + 1 >= static_cast<uint32_t>(every)) || heldMs >= HELD_CLEAN_MS;
}

// What the screens show of the link (audit P1-4). A link at the edge of BLE range, or a daemon
// restarting, drops and comes back within seconds: the screens show it lost only once it has been
// down LINK_LOST_AFTER_MS, and show it lost again at most LINK_PAINT_MS after they last showed it
// back. It comes back on screen at once.
constexpr uint32_t LINK_LOST_AFTER_MS = 10000;
constexpr uint32_t LINK_PAINT_MS = 30000;

class LinkShown {
 public:
  // Once per loop pass: true while the screens should show the link lost.
  bool lost(const bool linked, const uint32_t nowMs) {
    if (linked) {
      downSince = 0;
      if (shownLost) {
        shownLost = false;
        backAt = nowMs;
        cameBack = true;
      }
      return false;
    }
    if (downSince == 0) downSince = nowMs ? nowMs : 1;
    if (!shownLost && nowMs - downSince >= LINK_LOST_AFTER_MS && (!cameBack || nowMs - backAt >= LINK_PAINT_MS)) {
      shownLost = true;
    }
    return shownLost;
  }

 private:
  bool shownLost = false;
  bool cameBack = false;
  uint32_t downSince = 0;
  uint32_t backAt = 0;
};

}  // namespace agentlink
