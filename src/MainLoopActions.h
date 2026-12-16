#pragma once

class ActivityManager;
class GfxRenderer;
class MappedInputManager;

// Main-loop steps shared by src/main.cpp and the host sim.
namespace mainloop {
// The home button's light toggle and forced refresh, and the repaint when USB is plugged or
// unplugged. Call after the sleep guards, just before ActivityManager::loop().
void screenActions(GfxRenderer& renderer, MappedInputManager& mappedInput, ActivityManager& activities);
}  // namespace mainloop
