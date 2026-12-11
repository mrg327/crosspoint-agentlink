#pragma once
// Link mode B: a real agentlinkd, built from lib/AgentLink/CORE_REV, run in isolation (its own
// AGENTLINK_HOME, COPILOT_HOME, no USB scan, no BLE, no keep-awake) and talking to the sim over a
// pseudo-terminal it opens as its USB port (AGENTLINK_USB_PORT).

#include <AgentLink/Link.h>

#include <cstdint>
#include <string>
#include <vector>

namespace sim {

// The device end of the pty: a byte port like USB CDC.
class PtyPort : public agentlink::LinkPort {
 public:
  ~PtyPort() override;
  bool open();  // posix_openpt; false on failure
  const std::string& slavePath() const { return slave_; }
  size_t read(uint8_t* buf, size_t cap) override;  // non-blocking
  void write(const uint8_t* data, size_t len) override;

 private:
  int fd_ = -1;
  int slaveFd_ = -1;  // held open so the master never sees EIO/HUP when the daemon opens or closes the slave
  std::string slave_;
};

struct DaemonOptions {
  std::string binDir;     // holds agentlinkd, agentlink-hook, agentlink (from scripts/sim's core build)
  std::string homeDir;    // per-instance scratch; must be short (unix socket path limit)
  std::string usbPort;    // the pty slave path
  std::string logPath;    // daemon stdout+stderr
  int answerWindowS = 0;  // AGENTLINK_ANSWER_WINDOW_S (5-300) when nonzero; else the daemon's default
};

class RealDaemon {
 public:
  ~RealDaemon();  // stops the daemon and any hook still running
  // Installs the Copilot hooks into the scratch COPILOT_HOME, then starts agentlinkd.
  bool start(const DaemonOptions& opts);
  void stop();
  bool running();

  // Runs `agentlink-hook copilot <event>` with `json` on stdin, in the background (an ask_user
  // pre-tool hook blocks until the device answers). Returns a handle for hookDone/hookResult.
  // tty: the hook runs on a pseudo-terminal, like one fired from a terminal session; core then
  // treats the session as a terminal one.
  int hook(const std::string& event, const std::string& json, bool tty = false);
  // Non-blocking: whether the hook exited; its exit code and stdout once it did.
  bool hookDone(int handle);
  int hookExit(int handle);
  std::string hookStdout(int handle);

  // `agentlink <args...>` run to completion (status, sessions, ...); returns stdout.
  std::string cli(const std::vector<std::string>& args, int* exitCode = nullptr);

  // The environment every child gets: the isolation variables plus a scrubbed PATH/HOME.
  const std::vector<std::string>& env() const { return env_; }
  // Where hooks run (their cwd) and the scratch user home: both inside homeDir.
  std::string projectDir() const { return opts_.homeDir + "/proj"; }

 private:
  struct Hook;
  DaemonOptions opts_;
  int pid_ = -1;
  std::vector<std::string> env_;
  std::vector<Hook*> hooks_;
  int hookSeq_ = 0;
};

}  // namespace sim
