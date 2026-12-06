#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>
#include <AgentLink/Repaint.h>

#include <string>
#include <vector>

#include "AgentScreens.h"
#include "activities/Activity.h"

// Tap to type into a session's terminal (design canvas frame 11; core PROTOCOL.md §6a, KEYS).
//
// The device draws a QWERTY keyboard and sends its key rectangles (kb_start) and each tap as a
// stroke (kb_stroke); the daemon spells the word being tapped, types its best guess into the
// terminal (Kitty) and answers up to four candidates (kb_cands). A tap on a candidate swaps it in
// (kb_pick). `?12` switches to digits and symbols on the device, which sends kb_start again with
// the same kid. Send is held 1 s (the daemon's guard); accepted, the keyboard closes keeping what
// was typed (kb_end 0) and the screen goes back to the session. Back closes it the same way.
//
// The panel: the keyboard is drawn once on entry (a half refresh). Taps give no feedback of their
// own: the text box and the candidates repaint (one fast refresh) only once ~500 ms have passed
// since the last tap and what they show changed. The text box mirrors the daemon's composition,
// rebuilt from each kb_cands in order (the daemon owns the words; the device never sends text).
class AgentKeysActivity final : public Activity {
 public:
  AgentKeysActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return agentscreens::requestWaiting(); }

 private:
  enum class Err : uint8_t { None, Denied, Unsupported };
  struct Key {
    uint16_t cp = 0;
    agentscreens::Box box;
  };
  static constexpr size_t MAX_KEYS = agentlink::KB_MAX_KEYS;
  static constexpr size_t PENDING = 32;        // taps not yet answered, by seq
  static constexpr uint16_t CP_SEND = 0xFFFF;  // drawn here, never in kb_start: Send is a hold

  void buildLayout();
  bool sendLayout();
  // Mirrors one kb_cands into the composition.
  void apply(const agentlink::KbCands& c);
  void onPicked(uint8_t index);
  void handleTouch();
  void close(bool sent);
  int keyAt(int x, int y) const;
  int candAt(int x, int y) const;
  uint32_t contentHash() const;
  void repaint();
  std::string composed() const;

  uint32_t sid;
  uint32_t kid = 0;
  uint32_t seq = 0;
  uint32_t consumed = 0;  // kb_cands taken from the link
  uint32_t welcomes = 0;
  bool symbols = false;
  uint16_t pendingCp[PENDING] = {};

  // The composition as the daemon keeps it (keys.rs): its words, whether the next letter tap
  // extends the last word, and the symbol-glued prefix a pick keeps.
  std::vector<std::string> words;
  bool tapOpen = false;
  bool glue = false;
  std::string prefix;
  std::string cands[agentlink::KB_MAX_CANDS];
  uint8_t candCount = 0;
  uint8_t typed = agentlink::KB_ERR_NONE;
  Err err = Err::None;
  bool holdHint = false;  // Send let go before 1 s

  uint32_t pickCmd = 0;
  uint8_t pickIndex = 0;
  uint32_t sendCmd = 0;

  // Touch.
  bool down = false;
  int downKey = -1;
  int downCand = -1;
  int downX = 0, downY = 0, lastX = 0, lastY = 0;
  unsigned long downAt = 0;
  unsigned long lastTapAt = 0;

  // Layout and what the panel shows.
  Key keys[MAX_KEYS];
  int keyCount = 0;
  agentscreens::Box textBox;
  agentscreens::Box stripBox;
  agentscreens::Box backBox;
  std::string repo;
  uint32_t shownHash = 0;
  int paintsUntilHalf = 1;  // the keyboard's first paint is a half refresh
  bool closed = false;
};
#endif
