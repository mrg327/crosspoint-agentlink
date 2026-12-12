#include "SimHost.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>

namespace sim {
namespace {

struct State {
  uint64_t virtUs = 1'000'000;  // boot at t = 1 s, like a device past its bootloader
  bool wall = false;
  std::chrono::steady_clock::time_point wallBase = std::chrono::steady_clock::now();
  uint64_t wallBaseUs = 0;
  std::string dir = ".";
  Touch touch;
  bool buttons[static_cast<int>(Button::Count)] = {};
  bool usb = true;
  Frame frame;
  std::string frameBits;
  uint32_t frames = 0;
  int logicalW = 0, logicalH = 0, rot = 0;
  agentlink::LinkPort* port = nullptr;
  std::ofstream log;
  bool echo = false;
};

State& st() {
  static State s;
  return s;
}

const char* const kButtonNames[] = {"back", "confirm", "left", "right", "up", "down", "power", "home"};

}  // namespace

uint64_t nowUs() {
  auto& s = st();
  if (!s.wall) return s.virtUs;
  auto d = std::chrono::steady_clock::now() - s.wallBase;
  return s.wallBaseUs + std::chrono::duration_cast<std::chrono::microseconds>(d).count();
}
uint32_t nowMs() { return static_cast<uint32_t>(nowUs() / 1000); }

void advanceMs(uint32_t ms) {
  auto& s = st();
  if (s.wall)
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
  else
    s.virtUs += uint64_t(ms) * 1000;
}

void advanceUs(uint64_t us) {
  auto& s = st();
  if (s.wall)
    std::this_thread::sleep_for(std::chrono::microseconds(us));
  else
    s.virtUs += us;
}

void setWallClock(bool wall) {
  auto& s = st();
  if (wall == s.wall) return;
  if (wall) {
    s.wallBaseUs = s.virtUs;
    s.wallBase = std::chrono::steady_clock::now();
  } else {
    s.virtUs = nowUs();
  }
  s.wall = wall;
}
bool wallClock() { return st().wall; }

void setInstanceDir(const std::string& dir) { st().dir = dir; }
const std::string& instanceDir() { return st().dir; }
std::string sdRoot() { return st().dir + "/sd"; }

void setTouch(const Touch& t) { st().touch = t; }
const Touch& touch() { return st().touch; }

void setTouchLogical(bool down, int lx, int ly) {
  auto& s = st();
  // The panel size is the logical size, unturned for odd quarter turns.
  const bool swap = s.rot & 1;
  const int pw = swap ? s.logicalH : s.logicalW;
  const int ph = swap ? s.logicalW : s.logicalH;
  Touch t;
  t.down = down;
  // Same turns as GfxRenderer's rotateCoordinates (and logicalGray below).
  switch (s.rot) {
    case 1:
      t.x = ly;
      t.y = ph - 1 - lx;
      break;
    case 2:
      t.x = pw - 1 - lx;
      t.y = ph - 1 - ly;
      break;
    case 3:
      t.x = pw - 1 - ly;
      t.y = lx;
      break;
    default:
      t.x = lx;
      t.y = ly;
  }
  s.touch = t;
}

void setButton(Button b, bool down) { st().buttons[static_cast<int>(b)] = down; }
bool buttonDown(Button b) { return st().buttons[static_cast<int>(b)]; }
const char* buttonName(Button b) { return kButtonNames[static_cast<int>(b)]; }
bool buttonFromName(const char* name, Button& out) {
  for (int i = 0; i < static_cast<int>(Button::Count); ++i)
    if (strcmp(name, kButtonNames[i]) == 0) {
      out = static_cast<Button>(i);
      return true;
    }
  return false;
}

void setUsbPower(bool on) { st().usb = on; }
bool usbPower() { return st().usb; }

void publishFrame(const Frame& f) {
  auto& s = st();
  s.frameBits.assign(reinterpret_cast<const char*>(f.bits), size_t(f.stride) * f.panelH);
  s.frame = f;
  s.frame.bits = reinterpret_cast<const uint8_t*>(s.frameBits.data());
  s.frame.seq = ++s.frames;
}
const Frame& lastFrame() { return st().frame; }
uint32_t frameCount() { return st().frames; }

void setLogicalSize(int w, int h, int rotationQuarterTurns) {
  auto& s = st();
  s.logicalW = w;
  s.logicalH = h;
  s.rot = rotationQuarterTurns & 3;
}
int logicalW() { return st().logicalW; }
int logicalH() { return st().logicalH; }
int rotationQuarterTurns() { return st().rot; }

bool logicalGray(std::string& out, int& w, int& h) {
  auto& s = st();
  const Frame& f = s.frame;
  if (!f.seq) return false;
  const int pw = f.panelW, ph = f.panelH;
  const bool swap = s.rot & 1;
  w = swap ? ph : pw;
  h = swap ? pw : ph;
  out.assign(size_t(w) * h, '\0');
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      // Logical (x, y) to panel (px, py), the same turns GfxRenderer applies when drawing.
      int px, py;
      switch (s.rot) {
        case 1:  // 90° clockwise
          px = y;
          py = ph - 1 - x;
          break;
        case 2:
          px = pw - 1 - x;
          py = ph - 1 - y;
          break;
        case 3:  // 90° counter-clockwise
          px = pw - 1 - y;
          py = x;
          break;
        default:
          px = x;
          py = y;
      }
      const bool white = f.bits[size_t(py) * f.stride + px / 8] & (0x80 >> (px & 7));
      out[size_t(y) * w + x] = white ? char(255) : char(0);
    }
  return true;
}

void setPort(agentlink::LinkPort* port) { st().port = port; }
agentlink::LinkPort* port() { return st().port; }

void logLine(const char* text) {
  auto& s = st();
  char stamp[24];
  snprintf(stamp, sizeof stamp, "[%8.3f] ", nowUs() / 1e6);
  if (s.log.is_open()) s.log << stamp << text << '\n' << std::flush;
  if (s.echo) fprintf(stderr, "%s%s\n", stamp, text);
}
void setLogFile(const std::string& path) { st().log.open(path, std::ios::app); }
void setEcho(bool echo) { st().echo = echo; }

}  // namespace sim
