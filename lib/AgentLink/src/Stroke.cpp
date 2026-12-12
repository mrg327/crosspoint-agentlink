#include "AgentLink/Stroke.h"

namespace agentlink {

namespace {
StrokePoint point(const int x, const int y, const uint32_t ms) {
  return StrokePoint{static_cast<int16_t>(x), static_cast<int16_t>(y),
                     static_cast<uint16_t>(ms > 65535u ? 65535u : ms)};
}
}  // namespace

void StrokePath::begin(const int x, const int y) {
  pts[0] = point(x, y, 0);
  n = 1;
  last = pts[0];
  lastKept = true;
  stride = 1;
  skipped = 0;
  sampleCount = 0;
  moveCount = 0;
}

void StrokePath::add(const int x, const int y, const uint32_t ms) {
  const StrokePoint p = point(x, y, ms);
  ++sampleCount;
  if (p.x != last.x || p.y != last.y) ++moveCount;
  last = p;
  lastKept = false;
  if (n == 0) {  // no begin(): this is the first point
    pts[n++] = p;
    lastKept = true;
    return;
  }
  const int dx = p.x - pts[n - 1].x;
  const int dy = p.y - pts[n - 1].y;
  if (dx * dx + dy * dy < MIN_STEP_PX * MIN_STEP_PX) return;
  if (++skipped < stride) return;
  skipped = 0;
  if (n == KB_MAX_POINTS) halve();
  pts[n++] = p;
  lastKept = true;
}

void StrokePath::finish() {
  if (lastKept || n == 0) return;
  if (last.x == pts[n - 1].x && last.y == pts[n - 1].y) return;
  if (n == KB_MAX_POINTS) halve();
  pts[n++] = last;
  lastKept = true;
}

void StrokePath::halve() {
  // Points 0, 2, 4 …: the first stays; the caller appends the newest after.
  size_t k = 0;
  for (size_t i = 0; i < n; i += 2) pts[k++] = pts[i];
  n = k;
  stride *= 2;
  skipped = 0;
}

int StrokePath::extent() const {
  if (n == 0) return 0;
  int x0 = pts[0].x, x1 = x0, y0 = pts[0].y, y1 = y0;
  for (size_t i = 1; i < n; ++i) {
    if (pts[i].x < x0) x0 = pts[i].x;
    if (pts[i].x > x1) x1 = pts[i].x;
    if (pts[i].y < y0) y0 = pts[i].y;
    if (pts[i].y > y1) y1 = pts[i].y;
  }
  return (x1 - x0) > (y1 - y0) ? (x1 - x0) : (y1 - y0);
}

}  // namespace agentlink
