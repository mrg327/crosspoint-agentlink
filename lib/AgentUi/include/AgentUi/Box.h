#pragma once

#include <cstdint>

namespace agentui {

// A rectangle in screen pixels. Layout code takes the screen area as a Box and cuts it into
// zones; nothing assumes 480 x 800.
struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  constexpr int right() const { return x + w; }
  constexpr int bottom() const { return y + h; }
  constexpr bool empty() const { return w <= 0 || h <= 0; }
  constexpr bool contains(const int px, const int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  // `other` lies wholly inside this box.
  constexpr bool encloses(const Box& o) const {
    return o.x >= x && o.y >= y && o.x + o.w <= x + w && o.y + o.h <= y + h;
  }
  constexpr bool overlaps(const Box& o) const { return o.x < x + w && x < o.x + o.w && o.y < y + h && y < o.y + o.h; }

  // Cuts take a strip off one side and return it; this box keeps the rest. A cut larger than the
  // box takes all of it.
  Box cutTop(const int n) {
    const int k = clampCut(n, h);
    const Box out{x, y, w, k};
    y += k;
    h -= k;
    return out;
  }
  Box cutBottom(const int n) {
    const int k = clampCut(n, h);
    h -= k;
    return Box{x, y + h, w, k};
  }
  Box cutLeft(const int n) {
    const int k = clampCut(n, w);
    const Box out{x, y, k, h};
    x += k;
    w -= k;
    return out;
  }
  Box cutRight(const int n) {
    const int k = clampCut(n, w);
    w -= k;
    return Box{x + w, y, k, h};
  }

  constexpr Box inset(const int dx, const int dy) const {
    return Box{x + dx, y + dy, w - 2 * dx > 0 ? w - 2 * dx : 0, h - 2 * dy > 0 ? h - 2 * dy : 0};
  }
  constexpr Box inset(const int d) const { return inset(d, d); }
  // A box of `cw` x `ch` centred in this one (rounded to the left and up).
  constexpr Box centred(const int cw, const int ch) const { return Box{x + (w - cw) / 2, y + (h - ch) / 2, cw, ch}; }

 private:
  static constexpr int clampCut(const int n, const int size) { return n < 0 ? 0 : (n > size ? size : n); }
};

}  // namespace agentui
