#pragma once

#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_OTA)
#include <AgentLink/Ota.h>

#include <cstdint>

#include "AgentScreens.h"
#include "activities/Activity.h"

// Updating (docs/agentlink/MVP.md, Firmware update): opens on its own over any screen when the PC
// starts a firmware update, and owns the reader until it ends. Glyphs only: the arrow into the
// tray, a progress bar, the version in small type, the crossed-out PC while the link is away. The
// panel repaints at most once per 10% (fast refresh), with a half refresh on entry and for the
// ending: a check, then the restart into the new image; or a cross (cancelled, stopped), an
// hourglass (timed out) or the error disc with the reason, then back to where the reader was.
// Back cancels (the daemon is told: stopped).
class AgentOtaActivity final : public Activity {
 public:
  AgentOtaActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }
  // Chunks wait to be written: the main loop comes straight back.
  bool skipLoopDelay() override { return !ended; }

  // Main loop: opens the screen when a transfer starts and none is shown.
  static void showIfUpdating(GfxRenderer& renderer, MappedInputManager& mappedInput);

 private:
  static constexpr uint32_t ENDING_SHOWN_MS = 2500;
  static bool shown;

  // What render() draws (copied under the render lock).
  uint8_t decile = 0;  // percent / 10: the bar moves in tenths
  bool waiting = false;
  bool ended = false;
  agentlink::OtaEnd end = agentlink::OtaEnd::None;
  char ver[agentlink::OTA_VER_MAX + 1] = {};
  char msg[agentlink::OTA_MSG_MAX + 1] = {};
  bool firstPaint = true;

  uint32_t startEnds = 0;  // the engine's endCount() when the screen opened
  uint32_t endedAtMs = 0;
  agentscreens::Box backBox;
};
#endif
