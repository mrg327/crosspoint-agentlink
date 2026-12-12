#pragma once
// Internal seam between sim/input/Pins.cpp and Gt911Sim.cpp.

namespace sim {
// Brings the simulated GT911 up to date with sim::touch()/Home and drives its INT pin.
void gt911Sync();
// Level of the GT911 INT pin right now (LOW while a report frame is pending).
int gt911IntLevel();
// Runs the ISR attached to `pin`, if any, for the edge that just happened.
void pinEdge(int pin, int newLevel);
}  // namespace sim
