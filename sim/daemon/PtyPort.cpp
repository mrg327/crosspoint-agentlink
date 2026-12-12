#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>

#include "RealDaemon.h"

namespace sim {

PtyPort::~PtyPort() {
  if (slaveFd_ >= 0) ::close(slaveFd_);
  if (fd_ >= 0) ::close(fd_);
}

bool PtyPort::open() {
  fd_ = ::posix_openpt(O_RDWR | O_NOCTTY);
  if (fd_ < 0 || ::grantpt(fd_) != 0 || ::unlockpt(fd_) != 0) return false;
  const char* name = ::ptsname(fd_);
  if (!name) return false;
  slave_ = name;
  slaveFd_ = ::open(name, O_RDWR | O_NOCTTY);
  if (slaveFd_ < 0) return false;
  termios t{};
  if (::tcgetattr(slaveFd_, &t) == 0) {
    ::cfmakeraw(&t);
    ::tcsetattr(slaveFd_, TCSANOW, &t);
  }
  return ::fcntl(fd_, F_SETFL, ::fcntl(fd_, F_GETFL) | O_NONBLOCK) == 0;
}

size_t PtyPort::read(uint8_t* buf, size_t cap) {
  if (fd_ < 0) return 0;
  const ssize_t n = ::read(fd_, buf, cap);
  return n > 0 ? static_cast<size_t>(n) : 0;  // EAGAIN / EIO: nothing there
}

void PtyPort::write(const uint8_t* data, size_t len) {
  if (fd_ < 0) return;
  int waitedMs = 0;
  while (len > 0) {
    const ssize_t n = ::write(fd_, data, len);
    if (n > 0) {
      data += n;
      len -= static_cast<size_t>(n);
      continue;
    }
    if (errno != EAGAIN || waitedMs >= 500) return;  // the daemon is not reading: drop, like a full CDC FIFO
    pollfd p{fd_, POLLOUT, 0};
    ::poll(&p, 1, 20);
    waitedMs += 20;
  }
}

}  // namespace sim
