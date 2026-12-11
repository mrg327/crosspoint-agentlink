#include "RealDaemon.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

extern char** environ;

namespace sim {

namespace fs = std::filesystem;

// A hook runs detached (own session, orphaned): agentlink-hook then finds no terminal above it and
// the daemon holds ask_user for the device instead of typing into a terminal. Output and the exit
// code land in files, so polling needs no child handle.
struct RealDaemon::Hook {
  pid_t pgid = -1;
  std::string out, done;
};

namespace {

std::string slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

std::vector<char*> argvOf(const std::vector<std::string>& v) {
  std::vector<char*> out;
  for (const auto& s : v) out.push_back(const_cast<char*>(s.c_str()));
  out.push_back(nullptr);
  return out;
}

bool exited(pid_t pid, int* status = nullptr) {
  int st = 0;
  const pid_t r = ::waitpid(pid, &st, WNOHANG);
  if (r == pid && status) *status = st;
  return r == pid || r < 0;
}

}  // namespace

RealDaemon::~RealDaemon() { stop(); }

bool RealDaemon::start(const DaemonOptions& opts) {
  opts_ = opts;
  const std::string user = opts_.homeDir + "/user";
  std::error_code ec;
  fs::create_directories(user, ec);
  fs::create_directories(projectDir(), ec);

  // A whitelist, not a scrub: nothing of the real environment (HOME, TMUX*, KITTY*, AGENTLINK_*,
  // COPILOT_*) reaches the children. The pinned port makes core skip USB discovery; no BLE.
  env_ = {
      "PATH=" + opts_.binDir + ":/usr/bin:/bin:/usr/sbin:/sbin",
      "HOME=" + user,
      "TMPDIR=" + opts_.homeDir,
      "LANG=C",
      "AGENTLINK_HOME=" + opts_.homeDir,
      "COPILOT_HOME=" + user + "/.copilot",
      "AGENTLINK_USB_PORT=" + opts_.usbPort,
      "AGENTLINK_USB_IDS=ffff:ffff",
      "AGENTLINK_BLE=0",
      "AGENTLINK_KEEP_AWAKE=off",
      "AGENTLINK_PRESENCE=off",
      "AGENTLINK_WS_ADDR=127.0.0.1:0",
      "RUST_LOG=info",
  };
  if (opts_.answerWindowS > 0) env_.push_back("AGENTLINK_ANSWER_WINDOW_S=" + std::to_string(opts_.answerWindowS));

  int code = -1;
  cli({"hooks", "install", "copilot"}, &code);
  if (code != 0) return false;

  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&fa, 1, opts_.logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  posix_spawn_file_actions_adddup2(&fa, 1, 2);
  std::vector<std::string> args = {opts_.binDir + "/agentlinkd"};
  std::vector<std::string> envCopy = env_;
  auto argv = argvOf(args);
  auto envp = argvOf(envCopy);
  pid_t pid = -1;
  const int rc = ::posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), envp.data());
  posix_spawn_file_actions_destroy(&fa);
  if (rc != 0) return false;
  pid_ = pid;

  // Ready once the hook socket exists.
  const std::string sock = opts_.homeDir + "/hook.sock";
  for (int i = 0; i < 100; ++i) {
    struct stat st;
    if (::stat(sock.c_str(), &st) == 0) return true;
    if (!running()) return false;
    sleepMs(50);
  }
  return false;
}

bool RealDaemon::running() {
  if (pid_ <= 0) return false;
  if (exited(pid_)) {
    pid_ = -1;
    return false;
  }
  return true;
}

void RealDaemon::stop() {
  for (Hook* h : hooks_) {
    if (h->pgid > 0) ::killpg(h->pgid, SIGKILL);
    delete h;
  }
  hooks_.clear();
  if (pid_ > 0) {
    ::kill(pid_, SIGTERM);
    for (int i = 0; i < 40 && !exited(pid_); ++i) sleepMs(50);
    if (!exited(pid_)) {
      ::kill(pid_, SIGKILL);
      ::waitpid(pid_, nullptr, 0);
    }
    pid_ = -1;
  }
  // Only ever remove a directory made for the sim.
  if (!opts_.homeDir.empty() && fs::path(opts_.homeDir).filename().string().rfind("alsim-", 0) == 0) {
    std::error_code ec;
    fs::remove_all(opts_.homeDir, ec);
    opts_.homeDir.clear();
  }
}

int RealDaemon::hook(const std::string& event, const std::string& json, const bool tty) {
  const std::string base = opts_.homeDir + "/hook" + std::to_string(hookSeq_++);
  {
    std::ofstream in(base + ".in", std::ios::binary);
    in << json;
  }
  auto* h = new Hook;
  h->out = base + ".out";
  h->done = base + ".done";
  // The sleep lets the shell exit first, so the hook's parent is init.
  const char* script =
      tty ? "( sleep 0.2; /usr/bin/script -q /dev/null /bin/sh -c "
            "'\"$0\" copilot \"$1\" < \"$2\" > \"$3\" 2>/dev/null; echo $? > \"$4.tmp\"; mv \"$4.tmp\" \"$4\"' "
            "\"$1\" \"$2\" \"$3\" \"$4\" \"$5\" < /dev/null ) >/dev/null 2>&1 &"
          : "( sleep 0.2; \"$1\" copilot \"$2\" < \"$3\" > \"$4\" 2>/dev/null; echo $? > \"$5.tmp\"; mv \"$5.tmp\" "
            "\"$5\" )"
            " >/dev/null 2>&1 &";
  std::vector<std::string> args = {"/bin/sh", "-c",         script, "sh",   opts_.binDir + "/agentlink-hook",
                                   event,     base + ".in", h->out, h->done};
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addchdir_np(&fa, projectDir().c_str());
  posix_spawnattr_t attr;
  posix_spawnattr_init(&attr);
  posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID);
  std::vector<std::string> envCopy = env_;
  auto argv = argvOf(args);
  auto envp = argvOf(envCopy);
  pid_t pid = -1;
  const int rc = ::posix_spawn(&pid, "/bin/sh", &fa, &attr, argv.data(), envp.data());
  posix_spawn_file_actions_destroy(&fa);
  posix_spawnattr_destroy(&attr);
  if (rc != 0) {
    delete h;
    return -1;
  }
  ::waitpid(pid, nullptr, 0);  // the shell backgrounds the hook and exits at once
  h->pgid = pid;               // setsid: the session's process group id is the shell's pid
  hooks_.push_back(h);
  return static_cast<int>(hooks_.size()) - 1;
}

bool RealDaemon::hookDone(int handle) {
  if (handle < 0 || handle >= static_cast<int>(hooks_.size())) return false;
  return ::access(hooks_[handle]->done.c_str(), F_OK) == 0;
}

int RealDaemon::hookExit(int handle) {
  if (!hookDone(handle)) return -1;
  return atoi(slurp(hooks_[handle]->done).c_str());
}

std::string RealDaemon::hookStdout(int handle) {
  if (handle < 0 || handle >= static_cast<int>(hooks_.size())) return {};
  return slurp(hooks_[handle]->out);
}

std::string RealDaemon::cli(const std::vector<std::string>& args, int* exitCode) {
  if (exitCode) *exitCode = -1;
  int fds[2];
  if (::pipe(fds) != 0) return {};
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
  posix_spawn_file_actions_addopen(&fa, 2, (opts_.homeDir + "/cli.err").c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
  posix_spawn_file_actions_addclose(&fa, fds[0]);
  posix_spawn_file_actions_addclose(&fa, fds[1]);
  std::vector<std::string> full = {opts_.binDir + "/agentlink"};
  full.insert(full.end(), args.begin(), args.end());
  std::vector<std::string> envCopy = env_;
  auto argv = argvOf(full);
  auto envp = argvOf(envCopy);
  pid_t pid = -1;
  const int rc = ::posix_spawn(&pid, argv[0], &fa, nullptr, argv.data(), envp.data());
  posix_spawn_file_actions_destroy(&fa);
  ::close(fds[1]);
  if (rc != 0) {
    ::close(fds[0]);
    return {};
  }
  std::string out;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
  char buf[4096];
  while (std::chrono::steady_clock::now() < deadline) {
    pollfd p{fds[0], POLLIN, 0};
    if (::poll(&p, 1, 100) <= 0) continue;
    const ssize_t n = ::read(fds[0], buf, sizeof buf);
    if (n <= 0) break;
    out.append(buf, static_cast<size_t>(n));
  }
  ::close(fds[0]);
  int st = 0;
  for (int i = 0; i < 20 && !exited(pid, &st); ++i) sleepMs(50);
  if (::waitpid(pid, &st, WNOHANG) == 0) {
    ::kill(pid, SIGKILL);
    ::waitpid(pid, &st, 0);
  }
  if (exitCode) *exitCode = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
  return out;
}

}  // namespace sim
