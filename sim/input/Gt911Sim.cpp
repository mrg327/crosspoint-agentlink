// Simulated GT911 touch controller (the Xteink X4 Pro's digitizer, I2C 0x5D) driven by sim::touch()
// and the Home key. The real InputManager::pollGt911 runs unmodified against it.
//
// COORDINATE CONTRACT. sim::Touch x,y are in the PANEL-NATIVE frame that InputManager reports
// (after its swapXY/flip correction), in pixels:
//   X4 Pro: x = 0..799 along the panel's long edge, y = 0..479 along the short edge (800x480
//   landscape, origin top-left of the native framebuffer).
// InputManager hands callers the normalized point nx = x/799, ny = y/479; the firmware then runs
// GfxRenderer::tapToLogical(nx, ny), which turns the native frame into the logical (shown) frame:
//   Portrait:                 lx = 479 - y, ly = x
//   PortraitInverted:         lx = y,       ly = 799 - x
//   LandscapeClockwise:       lx = 799 - x, ly = 479 - y
//   LandscapeCounterClockwise lx = x,       ly = y
// so to tap logical (lx,ly) in Portrait the integrator passes x = ly, y = 479 - lx (invert the
// row above for other orientations). The raw<->native step here is an exact inverse of the SDK's
// mapping, so native in == native out; tapToLogical's float math can still land one pixel off.
//
// Frame model (what the SDK polls): status 0x814E has bit7 "buffer ready", bit4 "home key", bits0-3
// contact count; the host clears it after each read. A new frame is ready when the touch or Home
// state changes, and every 10 ms while a finger stays down. Only the latest state is kept, so a
// press shorter than one InputManager::update() interval can be missed (as on the real chip).

#include <Arduino.h>
#include <BoardConfig.h>
#include <Wire.h>

#include <algorithm>
#include <cstring>

#include "SimHost.h"
#include "SimInput.h"

namespace {

constexpr uint16_t REG_BASE = 0x8000;
constexpr uint16_t REG_CONFIG = 0x8047;
constexpr uint16_t REG_CONFIG_END = 0x80FE;  // checksum at 0x80FF, apply flag at 0x8100
constexpr uint16_t REG_FRESH = 0x8100;
constexpr uint16_t REG_STATUS = 0x814E;
constexpr uint16_t REG_POINTS = 0x8150;
constexpr uint32_t REPEAT_MS = 10;

class Gt911 : public sim::I2cDevice {
 public:
  Gt911() {
    // A valid config table so the SDK's INT-wake setup finds a good checksum (switch1 = rising edge).
    uint8_t sum = 0;
    for (uint16_t r = REG_CONFIG; r <= REG_CONFIG_END; ++r) sum = static_cast<uint8_t>(sum + regs[r - REG_BASE]);
    regs[0x80FF - REG_BASE] = static_cast<uint8_t>(-sum);
  }

  void write(const uint8_t* data, size_t len) override {
    if (len < 2) return;
    reg = static_cast<uint16_t>((data[0] << 8) | data[1]);
    for (size_t i = 2; i < len; ++i) store(static_cast<uint16_t>(reg + i - 2), data[i]);
  }

  size_t read(uint8_t* out, size_t len) override {
    sync();
    for (size_t i = 0; i < len; ++i) out[i] = load(static_cast<uint16_t>(reg + i));
    return len;
  }

  // Latest controller view; also moves INT when its level changes.
  void sync() {
    const sim::Touch& t = sim::touch();
    const bool home = sim::buttonDown(sim::Button::Home);
    const uint32_t now = sim::nowMs();
    const bool changed =
        t.down != lastDown || home != lastHome || (t.down && (t.x != lastX || t.y != lastY));
    if (changed || (t.down && !ready && now - clearedAt >= REPEAT_MS)) {
      ready = true;
      lastDown = t.down;
      lastHome = home;
      lastX = t.x;
      lastY = t.y;
    }
    updateInt();
  }

  int intLevel() const { return ready ? LOW : HIGH; }

 private:
  void store(uint16_t r, uint8_t v) {
    if (r == REG_STATUS) {
      if (v == 0) {
        ready = false;
        clearedAt = sim::nowMs();
      }
    } else if (r == REG_FRESH) {
      regs[REG_FRESH - REG_BASE] = 0;  // the controller consumes the table at once
    } else if (r >= REG_BASE && r < REG_BASE + sizeof(regs)) {
      regs[r - REG_BASE] = v;
    }
  }

  uint8_t load(uint16_t r) const {
    if (r == REG_STATUS) {
      if (!ready) return 0;
      return static_cast<uint8_t>(0x80 | (lastHome ? 0x10 : 0) | (lastDown ? 1 : 0));
    }
    if (r >= REG_POINTS && r < REG_POINTS + 8) return pointByte(r - REG_POINTS);
    return r >= REG_BASE && r < REG_BASE + sizeof(regs) ? regs[r - REG_BASE] : 0;
  }

  // One 8-byte contact record: [id], x lo/hi, y lo/hi, size lo/hi (id absent when coordsAtByte0).
  uint8_t pointByte(unsigned i) const {
    const auto& t = BoardConfig::ACTIVE.touch;
    uint16_t rawX, rawY;
    toRaw(lastX, lastY, rawX, rawY);
    uint8_t rec[8] = {};
    uint8_t* p = t.gt911CoordsAtByte0 ? rec : rec + 1;
    p[0] = rawX & 0xFF;
    p[1] = rawX >> 8;
    p[2] = rawY & 0xFF;
    p[3] = rawY >> 8;
    p[4] = 30;
    return rec[i];
  }

  // Exact inverse of the SDK's raw -> native step (swap, range map, flip).
  static void toRaw(int x, int y, uint16_t& rawX, uint16_t& rawY) {
    const auto& t = BoardConfig::ACTIVE.touch;
    const int w = t.rawMaxX - t.rawMinX;
    const int h = t.rawMaxY - t.rawMinY;
    x = std::clamp(x, 0, w);
    y = std::clamp(y, 0, h);
    if (t.flipX) x = w - x;
    if (t.flipY) y = h - y;
    const int sx = x + t.rawMinX;
    const int sy = y + t.rawMinY;
    rawX = static_cast<uint16_t>(t.swapXY ? sy : sx);
    rawY = static_cast<uint16_t>(t.swapXY ? sx : sy);
  }

  void updateInt() {
    const int level = intLevel();
    if (level == lastInt) return;
    lastInt = level;
    sim::pinEdge(BoardConfig::ACTIVE.touch.irq, level);
  }

  uint8_t regs[0x200] = {};  // 0x8000..0x81FF
  uint16_t reg = 0;
  bool ready = false;
  bool lastDown = false;
  bool lastHome = false;
  int lastX = 0, lastY = 0;
  int lastInt = HIGH;
  uint32_t clearedAt = 0;
};

struct Attach {
  Gt911 dev;
  Attach() {
    if (BoardConfig::ACTIVE.touch.i2cAddress) sim::i2cAttach(BoardConfig::ACTIVE.touch.i2cAddress, &dev);
  }
};
Attach& chip() {
  static Attach a;
  return a;
}
[[maybe_unused]] Attach& registered = chip();  // answers on the bus from startup

}  // namespace

namespace sim {
void gt911Sync() { chip().dev.sync(); }
int gt911IntLevel() {
  chip().dev.sync();
  return chip().dev.intLevel();
}
}  // namespace sim
