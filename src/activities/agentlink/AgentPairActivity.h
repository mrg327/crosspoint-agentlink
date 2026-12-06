#pragma once

#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_BLE)
#include <cstdint>

#include "AgentScreens.h"
#include "activities/Activity.h"

// BLE pairing (PLAN.md 4.1, "Pairing"): the passkey to type on the PC, very large, under the
// Bluetooth rune; the PC's name in the header when a link has told it. Glyphs only. It opens on its
// own over any screen when a PC starts pairing, and closes when the pairing ends (paired, failed,
// or the PC went). Back cancels: the PC is dropped and advertising pauses for 30 s.
class AgentPairActivity final : public Activity {
 public:
  AgentPairActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  // Awake while the PC waits for the passkey.
  bool preventAutoSleep() override { return true; }

  // Main loop: opens the screen when a pairing starts and none is shown.
  static void showIfPairing(GfxRenderer& renderer, MappedInputManager& mappedInput);

 private:
  static constexpr uint32_t SHOW_AFTER_MS = 600;
  static bool shown;

  // What render() draws.
  uint32_t passkey = 0;
  char host[33] = {};
  uint32_t seq = 0;
  int paintsUntilHalf = 1;  // the first paint is a half refresh
  agentscreens::Box backBox;
};
#endif
