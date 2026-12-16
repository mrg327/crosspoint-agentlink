#if defined(CROSSPOINT_AGENTLINK)
#include "AgentLoop.h"

#include "AgentLinkService.h"
#if defined(CROSSPOINT_AGENTLINK_BLE)
#include "activities/agentlink/AgentPairActivity.h"
#endif
#if defined(CROSSPOINT_AGENTLINK_OTA)
#include "activities/agentlink/AgentOtaActivity.h"
#endif

namespace agentloop {

bool step(GfxRenderer& renderer, MappedInputManager& mappedInput, const bool usbPower,
          const agentlink::Link::LineFn lineFn, void* lineCtx) {
  const bool ownsSerial = agentlinksvc::tick(usbPower, lineFn, lineCtx);
#if defined(CROSSPOINT_AGENTLINK_BLE)
  AgentPairActivity::showIfPairing(renderer, mappedInput);
#endif
#if defined(CROSSPOINT_AGENTLINK_OTA)
  AgentOtaActivity::showIfUpdating(renderer, mappedInput);
#endif
#if !defined(CROSSPOINT_AGENTLINK_BLE) && !defined(CROSSPOINT_AGENTLINK_OTA)
  (void)renderer;
  (void)mappedInput;
#endif
  return ownsSerial;
}

}  // namespace agentloop
#endif
