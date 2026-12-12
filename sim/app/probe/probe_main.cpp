// Boots the sim firmware without the scenario runner and writes one frame. Used while bringing up the sim.
#include <cstdio>
#include "SimHost.h"
#include "app/SimApp.h"

int main(int argc, char** argv) {
  sim::setInstanceDir(argc > 1 ? argv[1] : "build/sim/probe");
  sim::app::boot({});
  sim::app::run(500);
  std::printf("top=%s frames=%d\n", sim::app::topActivity().c_str(), sim::frameCount());
  return 0;
}
