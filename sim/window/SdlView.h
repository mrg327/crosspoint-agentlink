#pragma once
// The desktop window for `crosspoint-sim --window`: blits the last painted frame (logical, 1-bit
// as gray) and turns mouse and keys into touch, buttons and clock control. Built only with
// -DSIM_SDL=ON (the sim_window library, linked into crosspoint-sim alone).

namespace sim {

class SdlView {
 public:
  ~SdlView();
  // Opens the window at `scale` x the logical size (call after sim::app::boot()). False on failure.
  bool open(int scale, const char* title);
  // Handles pending events (input, pause/step keys). False once the window was closed.
  bool poll();
  // Space toggles the pause; while paused each '.' asks for one 100 ms step (takeSteps).
  bool paused() const { return paused_; }
  unsigned takeSteps() {
    const unsigned n = steps_;
    steps_ = 0;
    return n;
  }
  // Redraws when a new frame was painted (or an e-ink flash starts or ends).
  void present();

 private:
  void* window_ = nullptr;
  void* renderer_ = nullptr;
  void* texture_ = nullptr;
  int scale_ = 1, w_ = 0, h_ = 0;
  unsigned seq_ = 0;
  unsigned flashUntilMs_ = 0;
  unsigned steps_ = 0;
  bool dirty_ = true, mouseDown_ = false, paused_ = false;
};

}  // namespace sim
