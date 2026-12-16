#include "WsPort.h"

#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <random>

namespace sim {
namespace {

constexpr size_t kMaxMessage = 64 * 1024;
constexpr size_t kMaxQueued = 256;
constexpr int kMaxBackoffMs = 4000;

std::string base64(const uint8_t* d, size_t n) {
  static const char* const T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  for (size_t i = 0; i < n; i += 3) {
    const uint32_t v = (uint32_t(d[i]) << 16) | (i + 1 < n ? uint32_t(d[i + 1]) << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
    o += T[(v >> 18) & 63];
    o += T[(v >> 12) & 63];
    o += i + 1 < n ? T[(v >> 6) & 63] : '=';
    o += i + 2 < n ? T[v & 63] : '=';
  }
  return o;
}

}  // namespace

WsPort::WsPort(const std::string& hostPort) {
  const size_t c = hostPort.rfind(':');
  host_ = c == std::string::npos ? hostPort : hostPort.substr(0, c);
  port_ = c == std::string::npos ? "7878" : hostPort.substr(c + 1);
  if (host_.empty()) host_ = "127.0.0.1";
}

WsPort::~WsPort() { drop(); }

void WsPort::drop() {
  if (state_ == State::Open) loss_ = true;  // the link asks for a fresh welcome on the next connection
  if (fd_ >= 0) ::close(fd_);
  fd_ = -1;
  rx_.clear();
  partial_.clear();
  state_ = State::Idle;
  retryAt_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(backoffMs_);
  backoffMs_ = backoffMs_ * 2 > kMaxBackoffMs ? kMaxBackoffMs : backoffMs_ * 2;
}

void WsPort::startConnect() {
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* res = nullptr;
  if (::getaddrinfo(host_.c_str(), port_.c_str(), &hints, &res) != 0 || !res) return drop();
  fd_ = ::socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  if (fd_ < 0) {
    ::freeaddrinfo(res);
    return drop();
  }
  ::fcntl(fd_, F_SETFL, ::fcntl(fd_, F_GETFL) | O_NONBLOCK);
  const int one = 1;
  ::setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
#ifdef SO_NOSIGPIPE
  ::setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
  const int rc = ::connect(fd_, res->ai_addr, res->ai_addrlen);
  ::freeaddrinfo(res);
  if (rc != 0 && errno != EINPROGRESS) return drop();
  state_ = State::Connecting;
}

void WsPort::pump() {
  if (state_ == State::Idle) {
    if (std::chrono::steady_clock::now() < retryAt_) return;
    startConnect();
    if (state_ == State::Idle) return;
  }
  if (state_ == State::Connecting) {
    pollfd p{fd_, POLLOUT, 0};
    if (::poll(&p, 1, 0) <= 0) return;
    int err = 0;
    socklen_t len = sizeof err;
    ::getsockopt(fd_, SOL_SOCKET, SO_ERROR, &err, &len);
    if (err != 0 || (p.revents & (POLLERR | POLLHUP))) return drop();
    std::random_device rd;
    uint8_t nonce[16];
    for (auto& b : nonce) b = uint8_t(rd());
    key_ = base64(nonce, sizeof nonce);
    const std::string req = "GET / HTTP/1.1\r\nHost: " + host_ + ":" + port_ +
                            "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key_ +
                            "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    if (!sendAll(reinterpret_cast<const uint8_t*>(req.data()), req.size())) return drop();
    state_ = State::Handshake;
  }
  onReadable();
}

void WsPort::onReadable() {
  // Parse as data arrives: only one incomplete frame (at most a header + kMaxMessage) stays buffered,
  // so a long gap between reads never drops a healthy link.
  while (fd_ >= 0) {
    uint8_t buf[2048];
    const ssize_t n = ::recv(fd_, buf, sizeof buf, 0);
    if (n > 0) {
      rx_.insert(rx_.end(), buf, buf + n);
      if (state_ == State::Handshake && !parseHandshake()) continue;
      if (state_ == State::Open) parseFrames();
      continue;
    }
    if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) return drop();
    break;
  }
}

bool WsPort::parseHandshake() {
  static const uint8_t kEnd[4] = {'\r', '\n', '\r', '\n'};
  auto it = std::search(rx_.begin(), rx_.end(), kEnd, kEnd + 4);
  if (it == rx_.end()) {
    if (rx_.size() > 8192) drop();
    return false;
  }
  const std::string head(rx_.begin(), it);
  rx_.erase(rx_.begin(), it + 4);
  if (head.compare(0, 12, "HTTP/1.1 101") != 0) {
    drop();
    return false;
  }
  state_ = State::Open;
  backoffMs_ = 250;
  return true;
}

void WsPort::parseFrames() {
  size_t pos = 0;
  while (state_ == State::Open) {
    const size_t avail = rx_.size() - pos;
    if (avail < 2) break;
    const uint8_t* p = rx_.data() + pos;
    const bool fin = p[0] & 0x80;
    const uint8_t op = p[0] & 0x0f;
    const bool masked = p[1] & 0x80;
    uint64_t len = p[1] & 0x7f;
    size_t hdr = 2;
    if (len == 126) {
      if (avail < 4) break;
      len = (uint64_t(p[2]) << 8) | p[3];
      hdr = 4;
    } else if (len == 127) {
      if (avail < 10) break;
      len = 0;
      for (int i = 0; i < 8; ++i) len = (len << 8) | p[2 + i];
      hdr = 10;
    }
    if (len > kMaxMessage) return drop();
    const size_t maskLen = masked ? 4 : 0;
    if (avail < hdr + maskLen + len) break;
    std::vector<uint8_t> payload(p + hdr + maskLen, p + hdr + maskLen + len);
    if (masked)
      for (size_t i = 0; i < payload.size(); ++i) payload[i] ^= p[hdr + (i & 3)];
    pos += hdr + maskLen + len;
    switch (op) {
      case 0x0:  // continuation
      case 0x1:  // text (not used by the daemon; treated as a message too)
      case 0x2:  // binary
        if (op != 0x0) partial_.clear();
        partial_.insert(partial_.end(), payload.begin(), payload.end());
        if (partial_.size() > kMaxMessage) {
          partial_.clear();
          loss_ = true;
        } else if (fin) {
          if (inbox_.size() < kMaxQueued)
            inbox_.push_back(std::move(partial_));
          else
            loss_ = true;
          partial_.clear();
        }
        break;
      case 0x8:
        rx_.erase(rx_.begin(), rx_.begin() + pos);
        sendFrame(0x8, payload.data(), payload.size() < 2 ? payload.size() : 2);
        return drop();
      case 0x9:
        sendFrame(0xA, payload.data(), payload.size());
        break;
      default:
        break;
    }
  }
  if (state_ == State::Open) rx_.erase(rx_.begin(), rx_.begin() + pos);
}

bool WsPort::sendAll(const uint8_t* data, size_t len) {
  int waitedMs = 0;
  while (len > 0) {
#ifdef MSG_NOSIGNAL
    const ssize_t n = ::send(fd_, data, len, MSG_NOSIGNAL);
#else
    const ssize_t n = ::send(fd_, data, len, 0);
#endif
    if (n > 0) {
      data += n;
      len -= static_cast<size_t>(n);
      continue;
    }
    if (errno != EAGAIN || waitedMs >= 500) return false;
    pollfd p{fd_, POLLOUT, 0};
    ::poll(&p, 1, 20);
    waitedMs += 20;
  }
  return true;
}

void WsPort::sendFrame(uint8_t opcode, const uint8_t* data, size_t len) {
  if (fd_ < 0) return;
  std::vector<uint8_t> f;
  f.push_back(0x80 | opcode);
  if (len < 126) {
    f.push_back(0x80 | uint8_t(len));
  } else {
    f.push_back(0x80 | 126);
    f.push_back(uint8_t(len >> 8));
    f.push_back(uint8_t(len));
  }
  std::random_device rd;
  uint8_t mask[4];
  for (auto& b : mask) b = uint8_t(rd());
  f.insert(f.end(), mask, mask + 4);
  for (size_t i = 0; i < len; ++i) f.push_back(data[i] ^ mask[i & 3]);
  if (!sendAll(f.data(), f.size())) drop();
}

size_t WsPort::read(uint8_t* buf, size_t cap) {
  pump();
  if (inbox_.empty()) return 0;
  auto m = std::move(inbox_.front());
  inbox_.pop_front();
  if (m.size() > cap) {
    loss_ = true;
    return 0;
  }
  std::memcpy(buf, m.data(), m.size());
  return m.size();
}

void WsPort::write(const uint8_t* data, size_t len) {
  if (state_ != State::Open || len > 65535) return;
  sendFrame(0x2, data, len);
}

bool WsPort::takeLoss() {
  const bool l = loss_;
  loss_ = false;
  return l;
}

}  // namespace sim
