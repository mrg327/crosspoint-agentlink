// Drives the real SDK InputManager (X4 Pro: GT911 touch, GPIO buttons) from sim::setTouch /
// sim::setButton on the virtual clock, calling update() every 10 ms like the firmware's loop.

#include <Arduino.h>
#include <InputManager.h>

#include <cmath>
#include <cstdio>

#include "SimHost.h"

namespace {

int failures = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    ++failures;
    std::printf("FAIL: %s\n", what);
  }
}

constexpr int W = 800, H = 480;  // panel-native frame (see Gt911Sim.cpp)

struct Seen {
  bool homePress = false, homeTap = false, tap = false, swipe = false, longPress = false, pressed = false, released = false, held = false;
  float tx = -1, ty = -1, sx0 = 0, sy0 = 0, sx1 = 0, sy1 = 0, lx = -1, ly = -1;
  bool btnPressed[7] = {}, btnReleased[7] = {};
};

InputManager im;
Seen seen;

void poll() {
  im.update();
  float a, b, c, d;
  if (im.wasTouchTap(a, b)) seen.tap = true, seen.tx = a, seen.ty = b;
  if (im.wasSwipe(a, b, c, d)) seen.swipe = true, seen.sx0 = a, seen.sy0 = b, seen.sx1 = c, seen.sy1 = d;
  if (im.wasTouchLongPress(a, b)) seen.longPress = true, seen.lx = a, seen.ly = b;
  if (im.isTouchHeldAt(a, b)) seen.held = true;
  seen.homePress |= im.wasHomeKeyPressed();
  seen.homeTap |= im.wasHomeKeyTapped();
  seen.pressed |= im.wasTouchPressed();
  seen.released |= im.wasTouchReleased();
  for (uint8_t i = 0; i < 7; ++i) {
    seen.btnPressed[i] |= im.wasPressed(i);
    seen.btnReleased[i] |= im.wasReleased(i);
  }
}

void run(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 10) {
    sim::advanceMs(10);
    poll();
  }
}

void touchAt(int x, int y) { sim::setTouch({true, x, y}); }
void lift() { sim::setTouch({false, 0, 0}); }
void settle() {
  lift();
  run(300);
  seen = Seen{};
}

bool near(float got, int px, int span) { return std::fabs(got * (span - 1) - px) < 0.5f; }

void testTap() {
  touchAt(300, 200);
  run(80);
  lift();
  run(40);
  check(seen.pressed && seen.released, "tap: press and release edges");
  check(seen.tap, "tap: wasTouchTap");
  check(near(seen.tx, 300, W) && near(seen.ty, 200, H), "tap: coordinates are the touch-down point");
  check(!seen.swipe && !seen.longPress, "tap: not a swipe or long press");
  settle();
}

void testLongPress() {
  touchAt(123, 77);
  run(700);
  check(seen.longPress, "hold: long press while still down");
  check(near(seen.lx, 123, W) && near(seen.ly, 77, H), "hold: long press coordinates");
  check(!seen.tap, "hold: no tap while down");
  lift();
  run(40);
  check(!seen.swipe, "hold: not a swipe");
  settle();
}

void testSwipe() {
  const int x0 = 100, y = 240;
  for (int i = 0; i <= 10; ++i) {
    touchAt(x0 + i * 40, y);  // 400 px in ~100 ms
    run(10);
  }
  lift();
  run(40);
  check(seen.swipe, "swipe: wasSwipe");
  check(!seen.tap, "swipe: not a tap");
  check(near(seen.sx0, x0, W) && near(seen.sx1, x0 + 400, W), "swipe: start and end x");
  check(near(seen.sy0, y, H) && near(seen.sy1, y, H), "swipe: y unchanged");
  settle();
}

void testButtons() {
  struct Map {
    sim::Button button;
    uint8_t index;
    const char* name;
  } map[] = {{sim::Button::Up, InputManager::BTN_UP, "Up"},
             {sim::Button::Down, InputManager::BTN_DOWN, "Down"},
             {sim::Button::Power, InputManager::BTN_POWER, "Power"}};
  for (const auto& m : map) {
    char msg[64];
    sim::setButton(m.button, true);
    run(60);
    std::snprintf(msg, sizeof msg, "button %s: pressed", m.name);
    check(seen.btnPressed[m.index] && im.isPressed(m.index), msg);
    sim::setButton(m.button, false);
    run(60);
    std::snprintf(msg, sizeof msg, "button %s: released", m.name);
    check(seen.btnReleased[m.index] && !im.isPressed(m.index), msg);
    seen = Seen{};
  }
}

void testHomeKey() {
  sim::setButton(sim::Button::Home, true);
  run(60);
  sim::setButton(sim::Button::Home, false);
  run(60);
  check(seen.homePress && seen.homeTap, "home key: press edge and tap");
  seen = Seen{};
}

}  // namespace

int main() {
  im.begin();
  check(im.hasTouch(), "touch controller found on the fake bus");
  testTap();
  testLongPress();
  testSwipe();
  testButtons();
  testHomeKey();
  if (failures == 0) std::printf("input_test: all passed\n");
  return failures == 0 ? 0 : 1;
}
