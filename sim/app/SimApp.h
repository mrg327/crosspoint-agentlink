#pragma once
// The firmware as the sim runs it (sim/app): boot like main.cpp's setup(), then one loop() turn per
// step. Everything between here and the hardware fakes is the real firmware source.

#include <cstdint>
#include <string>

namespace agentlink {
class Link;
}

namespace sim::app {

struct BootOptions {
  // Settings as a user would have them after onboarding (pairing done, desk mode on).
  bool usbPower = true;
};

// Mounts the instance's SD dir, loads settings, sets up the renderer and input, opens the agent
// home. Call once per process, after sim::setInstanceDir() and sim::setPort().
void boot(const BootOptions& opts);

// One firmware loop() turn: input update, link tick, activity loop, render if requested. Does not
// move the clock.
void loopOnce();

// Moves the clock by `ms` in steps of `stepMs`, running loopOnce() after each step. In wall-clock
// mode it sleeps instead, so a real daemon sees real time.
void run(uint32_t ms, uint32_t stepMs = 10);

// The device's link (model, detail, state) for checks.
agentlink::Link* link();

// The name of the top activity (Activity::name), e.g. "AgentHome", "Agents", "AgentKeys".
std::string topActivity();

}  // namespace sim::app
