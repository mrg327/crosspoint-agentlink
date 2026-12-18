#pragma once

#include <AgentLink/Link.h>

class GfxRenderer;
class MappedInputManager;

// AgentLink's part of the main loop, shared by src/main.cpp and the host sim.
namespace agentloop {
// Ticks the link and raises the pairing and update screens when they are due.
// Returns true while AgentLink owns serial input (see agentlinksvc::tick).
bool step(GfxRenderer& renderer, MappedInputManager& mappedInput, bool usbPower, agentlink::Link::LineFn lineFn,
          void* lineCtx);
}  // namespace agentloop
