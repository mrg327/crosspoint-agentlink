// WsPort end to end: an isolated real agentlinkd (its own AGENTLINK_HOME, no USB, no BLE) serving
// ws:// on a free loopback port, and an agentlink::Link over WsPort that must reach Linked.
// Never touches the user's daemon on 127.0.0.1:7878. Env: SIM_CORE_BIN (else core_build.py runs).
#include <AgentLink/Link.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "../WsPort.h"
#include "SimHost.h"

using namespace agentlink;

namespace {

int failures = 0;

#define CHECK(cond)                                              \
  do {                                                           \
    if (!(cond)) {                                               \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                \
    }                                                            \
  } while (0)

std::string dirOf(const std::string& p) { return p.substr(0, p.rfind('/')); }

std::string coreBin() {
  if (const char* e = std::getenv("SIM_CORE_BIN")) return e;
  const std::string cmd =
      "python3 '" + dirOf(__FILE__) + "/../../daemon/core_build.py' '" + dirOf(__FILE__) + "/../../..'";
  FILE* p = popen(cmd.c_str(), "r");
  char line[1024] = {};
  std::string s;
  if (p && fgets(line, sizeof line, p)) s = line;
  if (p) pclose(p);
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}

// Binds port 0 on loopback and closes again: a port nothing else is likely to take in the next moment.
int freePort() {
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t len = sizeof a;
  int port = 0;
  if (fd >= 0 && ::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 &&
      ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &len) == 0)
    port = ntohs(a.sin_port);
  if (fd >= 0) ::close(fd);
  return port;
}

}  // namespace

int main() {
  sim::setWallClock(true);
  const std::string bin = coreBin();
  if (bin.empty()) {
    std::printf("FAIL no core binaries (SIM_CORE_BIN or core_build.py)\n");
    return 1;
  }
  const int port = freePort();
  CHECK(port > 0);

  char tmpl[] = "/tmp/alsim-XXXXXX";  // short: it holds a unix socket
  if (!mkdtemp(tmpl)) return 1;
  const std::string home = tmpl;
  std::filesystem::create_directories(home + "/user");

  // A whitelist, like RealDaemon: nothing of the real environment reaches the daemon.
  std::vector<std::string> env = {
      "PATH=" + bin + ":/usr/bin:/bin",
      "HOME=" + home + "/user",
      "TMPDIR=" + home,
      "LANG=C",
      "AGENTLINK_HOME=" + home,
      "COPILOT_HOME=" + home + "/user/.copilot",
      "AGENTLINK_USB_PORT=" + home + "/no-such-port",
      "AGENTLINK_USB_IDS=ffff:ffff",
      "AGENTLINK_BLE=0",
      "AGENTLINK_KEEP_AWAKE=off",
      "AGENTLINK_PRESENCE=off",
      "AGENTLINK_WS_ADDR=127.0.0.1:" + std::to_string(port),
      "RUST_LOG=info",
  };
  std::vector<char*> envp;
  for (auto& e : env) envp.push_back(e.data());
  envp.push_back(nullptr);
  const std::string exe = bin + "/agentlinkd";
  char* argv[] = {const_cast<char*>(exe.c_str()), nullptr};
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&fa, 1, (home + "/daemon.log").c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  posix_spawn_file_actions_adddup2(&fa, 1, 2);
  pid_t pid = -1;
  const int rc = ::posix_spawn(&pid, exe.c_str(), &fa, nullptr, argv, envp.data());
  posix_spawn_file_actions_destroy(&fa);
  CHECK(rc == 0);
  if (rc != 0) return 1;

  sim::WsPort ws("127.0.0.1:" + std::to_string(port));
  CHECK(ws.messageFramed());
  LinkConfig cfg;
  cfg.board = "x4pro";
  cfg.fw = "2.1.0-agentlink";
  cfg.uid[0] = 0x02;
  cfg.uid[5] = static_cast<uint8_t>(getpid());
  cfg.dispW = 480;
  cfg.dispH = 800;
  cfg.nbtn = 7;
  cfg.touch = true;
  Link link(ws, cfg);

  const uint32_t start = sim::nowMs();
  while (sim::nowMs() - start < 15000 && link.state() != LinkState::Linked) {
    link.tick(sim::nowMs());
    usleep(5000);
  }
  CHECK(link.state() == LinkState::Linked);
  CHECK(ws.open());
  std::printf("ws linked %u ms after spawn (minor %u, host %s)\n", sim::nowMs() - start, link.peerMinor(),
              link.hostName());

  ::kill(pid, SIGTERM);
  int status = 0;
  for (int i = 0; i < 100 && ::waitpid(pid, &status, WNOHANG) == 0; ++i) usleep(50000);
  if (::waitpid(pid, &status, WNOHANG) == 0) {
    ::kill(pid, SIGKILL);
    ::waitpid(pid, &status, 0);
  }
  std::error_code ec;
  std::filesystem::remove_all(home, ec);
  std::printf(failures ? "FAILED\n" : "ok\n");
  return failures ? 1 : 0;
}
