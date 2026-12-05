#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <CrossPointSettings.h>
#include <HalDisplay.h>

#include "agentlink/AgentLinkService.h"

// Shared by the Agents screens.
namespace agentscreens {

// Fast refreshes with a half refresh every N paints to clear ghosting, N being the reader's
// "Refresh frequency" setting (the same cycle as ReaderUtils::displayWithRefreshCycle).
inline HalDisplay::RefreshMode nextRefresh(int& paintsUntilHalf) {
  if (paintsUntilHalf <= 1) {
    paintsUntilHalf = SETTINGS.getRefreshFrequency();
    return HalDisplay::HALF_REFRESH;
  }
  --paintsUntilHalf;
  return HalDisplay::FAST_REFRESH;
}

// The Agents screens keep the reader awake only while a request waits; otherwise the normal
// auto-sleep applies (a button press restarts its timer in the main loop).
inline bool requestWaiting() {
  const agentlink::Link* link = agentlinksvc::link();
  return link && link->model().waitingCount() > 0;
}

}  // namespace agentscreens
#endif
