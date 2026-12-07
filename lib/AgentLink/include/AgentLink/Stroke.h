#pragma once

#include <cstddef>
#include <cstdint>

#include "AgentLink/Link.h"

// The keyboard's touch path (core PROTOCOL.md §6a, kb_stroke) and what a finished touch means.
namespace agentlink {

// A stroke whose extent (the larger of its width and height) stays under this is a tap; the
// daemon reads it the same way (agentlink-keys TAP_SLOP_PX).
constexpr int KB_TAP_SLOP_PX = 18;

// The path of one touch, sampled each loop pass while the finger is down. A sample closer than
// MIN_STEP_PX to the last point kept is skipped (the last sample still ends the path). No heap:
// at most KB_MAX_POINTS points; a longer path is thinned evenly (every other point, then only
// every 2nd, 4th … new one), never cut, and keeps its first and last points.
class StrokePath {
 public:
  static constexpr int MIN_STEP_PX = 3;

  // Touch-down at (x, y): the first point, at 0 ms.
  void begin(int x, int y);
  // A sample while the finger is down, `ms` since touch-down.
  void add(int x, int y, uint32_t ms);
  // The finger lifted: the last sample ends the path.
  void finish();

  const StrokePoint* points() const { return pts; }
  size_t size() const { return n; }
  // The larger of the width and height of the points kept: what the daemon measures.
  int extent() const;
  // Samples taken (add calls) and how many of them moved: the touch rate, for the log.
  uint32_t samples() const { return sampleCount; }
  uint32_t moves() const { return moveCount; }
  uint32_t durationMs() const { return last.ms; }

 private:
  void halve();

  StrokePoint pts[KB_MAX_POINTS];
  size_t n = 0;
  StrokePoint last;       // the latest sample, kept or not
  bool lastKept = false;  // `last` is pts[n - 1]
  uint32_t stride = 1;    // keep one candidate point in this many (doubles at each halving)
  uint32_t skipped = 0;   // candidates skipped since the last kept point
  uint32_t sampleCount = 0;
  uint32_t moveCount = 0;
};

// What a finished touch on the keyboard does.
enum class StrokeKind : uint8_t {
  Tap,     // kb_stroke of the down and lift points (or the key's own action)
  Swipe,   // kb_stroke of the whole path: one word
  Ignore,  // nothing
};

// `swipeable`: the touch started on a letter key, away from the back edge (the symbols layer has
// no letters, so it is tap only). `extent`: StrokePath::extent(). `endsOnStartKey`: the last
// point is still on the key it started on. A tap must stay on its key; a swipe need not.
constexpr StrokeKind classifyStroke(const bool swipeable, const int extent, const bool endsOnStartKey) {
  if (extent < KB_TAP_SLOP_PX) return endsOnStartKey ? StrokeKind::Tap : StrokeKind::Ignore;
  return swipeable ? StrokeKind::Swipe : StrokeKind::Ignore;
}

}  // namespace agentlink
