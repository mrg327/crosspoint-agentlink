#pragma once
// Runs a parsed scenario against a Target (the firmware, or a fake in tests).

#include <AgentLink/Model.h>

#include <cstdint>
#include <string>
#include <vector>

#include "Scenario.h"
#include "ScriptPort.h"

namespace sim {

// The app as the interpreter sees it. main.cpp implements it over sim::app; tests use a fake.
class Target {
 public:
  virtual ~Target() = default;
  virtual void boot() = 0;
  // Advances the clock by `ms` and runs the firmware loop (see sim::app::run).
  virtual void run(uint32_t ms) = 0;
  virtual std::string topActivity() = 0;
  // The device's session model; nullptr before boot.
  virtual const agentlink::Model* model() = 0;
  // 1 linked, 0 searching, -1 no link object yet.
  virtual int linkState() = 0;
  // The screen as the user sees it: 8-bit gray, logical orientation (sim::logicalGray).
  virtual bool screen(std::string& gray, int& w, int& h) = 0;
};

// Link mode B: the real daemon and its hooks. Implemented in main.cpp over sim/daemon.
class DaemonControl {
 public:
  virtual ~DaemonControl() = default;
  virtual bool start(std::string& err) = 0;
  virtual int hook(const std::string& event, const std::string& json, bool tty) = 0;
  virtual bool hookDone(int handle) = 0;
  virtual int hookExit(int handle) = 0;
  virtual std::string hookStdout(int handle) = 0;
};

struct RunOptions {
  std::string name;        // scenario name: its golden directory
  std::string outDir;      // PNGs and result.json go here
  std::string goldenRoot;  // goldens are <goldenRoot>/<name>/<shot>.png
  std::string logPath;     // the device log, for `expect log`
  bool update = false;     // write goldens instead of comparing
};

struct ShotResult {
  std::string name;
  std::string status;  // match | mismatch | missing | updated | new
  size_t diffPixels = 0;
};

struct RunResult {
  std::string name;
  bool ok = true;
  std::vector<std::string> failures;
  std::vector<ShotResult> shots;
  uint32_t frames = 0;
  uint32_t durationMs = 0;
};

// `wire` and `daemon` may be null (the commands that need them then fail with a clear message).
RunResult runScenario(const Scenario& scenario, Target& target, Wire* wire, DaemonControl* daemon,
                      const RunOptions& opts);

std::string resultJson(const RunResult& r);

}  // namespace sim
