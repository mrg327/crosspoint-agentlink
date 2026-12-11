#pragma once
// The host simulator's shared state: the one seam between the fakes (sim/shim, sim/hal, sim/input),
// the app glue (sim/app), the link ports (sim/runner, sim/daemon) and the scenario runner.
// Single-threaded: everything runs on the scenario thread.

#include <cstddef>
#include <cstdint>
#include <string>

namespace agentlink {
class LinkPort;
}

namespace sim {

// ---- Clock (sim/host) -------------------------------------------------------------------------
// Virtual by default: millis() moves only when advanceMs() is called, so holds cost nothing. In
// wall mode (a real daemon on the other side) nowMs() follows the host's steady clock.
uint32_t nowMs();
uint64_t nowUs();
void advanceMs(uint32_t ms);
void advanceUs(uint64_t us);
void setWallClock(bool wall);
bool wallClock();

// ---- Instance (sim/host) ----------------------------------------------------------------------
// The instance's private directory: the SD card root lives in <dir>/sd, NVS in <dir>/nvs.
void setInstanceDir(const std::string& dir);
const std::string& instanceDir();
std::string sdRoot();

// ---- Input state (written by the scenario runner, read by sim/input) --------------------------
// Touch in panel-native pixels (x along the 800 px edge, as the framebuffer is stored). sim/input
// turns it into the touch controller's raw axes.
struct Touch {
  bool down = false;
  int x = 0;
  int y = 0;
};
void setTouch(const Touch& t);
const Touch& touch();
// Touch at logical screen pixels (the PNG as saved): turned to panel pixels with the renderer's
// orientation (setLogicalSize). Scenarios use this one.
void setTouchLogical(bool down, int lx, int ly);

enum class Button : uint8_t { Back, Confirm, Left, Right, Up, Down, Power, Home, Count };
void setButton(Button b, bool down);
bool buttonDown(Button b);
const char* buttonName(Button b);
bool buttonFromName(const char* name, Button& out);

// USB power as the board sees it (gpio.isUsbConnected()).
void setUsbPower(bool on);
bool usbPower();

// ---- Frames (published by sim/hal's EInkDisplay, consumed by the runner) ----------------------
// A painted frame: 1 bit per pixel, MSB first, 1 = white, in the panel's native orientation as the
// renderer wrote it. `logicalW/H` and `rotation` let the consumer turn it to the logical view.
struct Frame {
  const uint8_t* bits = nullptr;
  uint16_t panelW = 0;
  uint16_t panelH = 0;
  uint16_t stride = 0;  // bytes per row
  uint32_t seq = 0;     // 1, 2, ... per displayBuffer
  int refreshMode = 0;  // HalDisplay::RefreshMode
};
void publishFrame(const Frame& f);
// The last painted frame (bits stay valid until the next publish); seq 0 before any.
const Frame& lastFrame();
uint32_t frameCount();

// Converts the last frame to logical (portrait) 8-bit gray, 0 black / 255 white. Returns false if
// no frame was painted yet.
bool logicalGray(std::string& out, int& w, int& h);

// The logical size of the screen (the frame turned the way the user sees it). Set by sim/app after
// the renderer is set up.
void setLogicalSize(int w, int h, int rotationQuarterTurns);
int logicalW();
int logicalH();
int rotationQuarterTurns();

// ---- Link port (provided by the runner: scripted, or a pty to a real daemon) ------------------
// nullptr: no transport (the reader shows "no link").
void setPort(agentlink::LinkPort* port);
agentlink::LinkPort* port();

// ---- Log (shims' Serial and LOG_* go here) ----------------------------------------------------
// When quiet, device log lines are kept in the instance's log file only.
void logLine(const char* text);
void setLogFile(const std::string& path);
void setEcho(bool echo);

}  // namespace sim
