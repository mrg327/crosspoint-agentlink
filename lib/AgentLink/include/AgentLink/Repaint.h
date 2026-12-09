#pragma once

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
// Desk mode, on a USB host: PLAN 7.11).
constexpr uint32_t COSMETIC_REPAINT_MS = 60000;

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

}  // namespace agentlink
