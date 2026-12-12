// The AgentLink library as a device on a pseudo-terminal, for tools/usb_e2e.py: the same Link the
// firmware runs, with the pty master standing in for USB Serial/JTAG. Prints `PTY <path>`, then a
// line per change; takes commands on stdin:
//   approve RID HOLD_MS | rule RID HOLD_MS | deny RID | reply RID OPT HOLD_MS | detail RID | focus SID RID | quit
#include <AgentLink/Link.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

using namespace agentlink;

namespace {

class PtyPort : public LinkPort {
 public:
  explicit PtyPort(int fd) : fd(fd) {}
  size_t read(uint8_t* buf, size_t cap) override {
    const ssize_t n = ::read(fd, buf, cap);
    return n > 0 ? static_cast<size_t>(n) : 0;  // EIO while nobody holds the slave open
  }
  void write(const uint8_t* data, size_t len) override {
    while (len > 0) {
      const ssize_t n = ::write(fd, data, len);
      if (n <= 0) {
        if (errno == EAGAIN) {
          usleep(1000);
          continue;
        }
        return;
      }
      data += n;
      len -= static_cast<size_t>(n);
    }
  }

 private:
  int fd;
};

uint32_t millisNow() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<uint32_t>(ts.tv_sec * 1000ull + ts.tv_nsec / 1000000ull);
}

void report(const Link& link) {
  printf("STATE %s host=%s minor=%u\n", link.state() == LinkState::Linked ? "linked" : "searching", link.hostName(),
         link.peerMinor());
  const Model& m = link.model();
  printf("SESSIONS %zu\n", m.sessionCount());
  uint8_t order[MAX_SESSIONS];
  const size_t n = m.ordered(order, MAX_SESSIONS);
  for (size_t i = 0; i < n; ++i) {
    const Session& s = m.session(order[i]);
    printf("SESSION sid=%u agent=%u state=%u repo=%s tool=%s\n", s.sid, s.agent, s.state, s.repo, s.tool);
  }
  for (size_t i = 0; i < m.attentionCount(); ++i) {
    const Attention& a = m.attention(i);
    printf("ATTENTION rid=%u sid=%u kind=%u acts=%u len=%u rv=%u rl=%u la=%u lr=%u title=%s text=%s\n", a.rid, a.sid,
           a.kind, a.acts, a.textLen, a.rv, a.rl, a.addN, a.delN, a.title, a.text);
  }
  const Detail& d = link.detail();
  if (d.rid) {
    printf("DETAIL rid=%u rv=%u len=%u total=%u done=%d failed=%d\n", d.rid, d.rv, d.len, d.total, d.done, d.failed);
    // A finished review body, its line breaks as \n, for the end-to-end run to compare.
    if (d.rv && d.done) {
      printf("REVIEW body=");
      for (uint32_t i = 0; i < d.len; ++i) {
        if (d.text[i] == '\n') {
          printf("\\n");
        } else {
          putchar(d.text[i]);
        }
      }
      printf("\n");
    }
  }
  const CmdOutcome& o = link.lastOutcome();
  if (o.id) printf("RESULT re=%u ok=%d err=%u msg=%s\n", o.id, o.ok, o.err, o.msg);
  printf("END\n");
  fflush(stdout);
}

void line(const char* s, size_t n, void*) {
  printf("TEXT %.*s\n", static_cast<int>(n), s);
  fflush(stdout);
}

}  // namespace

int main() {
  const int master = posix_openpt(O_RDWR | O_NOCTTY);
  if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0) {
    perror("pty");
    return 1;
  }
  termios tio{};
  tcgetattr(master, &tio);
  cfmakeraw(&tio);
  tcsetattr(master, TCSANOW, &tio);
  fcntl(master, F_SETFL, O_NONBLOCK);
  // Keep a slave fd open so reads return EAGAIN rather than EIO before the daemon opens it.
  const char* path = ptsname(master);
  const int slave = open(path, O_RDWR | O_NOCTTY);
  if (slave >= 0) {
    tcgetattr(slave, &tio);
    cfmakeraw(&tio);
    tcsetattr(slave, TCSANOW, &tio);
  }
  printf("PTY %s\n", path);
  fflush(stdout);
  fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK);

  PtyPort port(master);
  LinkConfig cfg;
  cfg.board = "xteink-x4";
  cfg.fw = "0.1.0-e2e";
  const uint8_t uid[8] = {0x34, 0x85, 0x18, 0x01, 0x02, 0x03, 0x00, 0x00};
  memcpy(cfg.uid, uid, sizeof(uid));
  cfg.dispW = 480;
  cfg.dispH = 800;
  cfg.nbtn = 7;
  static Link link(port, cfg);
  link.setLineHandler(&line, nullptr);

  uint32_t seen = 0;
  char cmd[256];
  size_t cmdLen = 0;
  while (true) {
    pollfd fds[2] = {{master, POLLIN, 0}, {STDIN_FILENO, POLLIN, 0}};
    poll(fds, 2, 10);
    link.tick(millisNow());
    if (link.version() != seen) {
      seen = link.version();
      report(link);
    }
    char c;
    while (::read(STDIN_FILENO, &c, 1) == 1) {
      if (c != '\n') {
        if (cmdLen + 1 < sizeof(cmd)) cmd[cmdLen++] = c;
        continue;
      }
      cmd[cmdLen] = '\0';
      cmdLen = 0;
      unsigned a = 0, b = 0, h = 0;
      uint32_t id = 0;
      if (sscanf(cmd, "approve %u %u", &a, &h) == 2) {
        id = link.approve(a, h);
      } else if (sscanf(cmd, "rule %u %u", &a, &h) == 2) {
        id = link.approveRule(a, h);
      } else if (sscanf(cmd, "deny %u", &a) == 1) {
        id = link.deny(a);
      } else if (sscanf(cmd, "reply %u %u %u", &a, &b, &h) == 3) {
        id = link.reply(a, static_cast<uint8_t>(b), h);
      } else if (sscanf(cmd, "detail %u", &a) == 1) {
        id = link.fetchDetail(a);
      } else if (sscanf(cmd, "review %u", &a) == 1) {
        id = link.fetchReview(a);
      } else if (sscanf(cmd, "focus %u %u", &a, &b) == 2) {
        id = link.focus(a, b);
      } else if (strcmp(cmd, "quit") == 0) {
        return 0;
      }
      printf("SENT %u\n", id);
      fflush(stdout);
    }
  }
}
