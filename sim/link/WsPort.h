#pragma once
// Link port to a running agentlinkd over its WebSocket transport (ws://127.0.0.1:7878/ by default).
// Each Binary message is one whole protocol envelope (no COBS, no CRC). A minimal RFC 6455 client:
// non-blocking, single-threaded, polled from read(); reconnects with a backoff while the daemon is
// not there (read() returns 0, so the reader shows "no link").

#include <AgentLink/Link.h>

#include <chrono>
#include <deque>
#include <string>
#include <vector>

namespace sim {

class WsPort : public agentlink::LinkPort {
 public:
  explicit WsPort(const std::string& hostPort = "127.0.0.1:7878");
  ~WsPort() override;

  size_t read(uint8_t* buf, size_t cap) override;
  void write(const uint8_t* data, size_t len) override;
  bool messageFramed() const override { return true; }
  bool takeLoss() override;

  bool open() const { return state_ == State::Open; }
  // Drives the connection without reading (for callers that only wait for the link).
  void pump();

 private:
  enum class State : uint8_t { Idle, Connecting, Handshake, Open };

  void startConnect();
  void drop();
  void onReadable();
  bool parseHandshake();
  void parseFrames();
  void sendFrame(uint8_t opcode, const uint8_t* data, size_t len);
  bool sendAll(const uint8_t* data, size_t len);

  std::string host_, port_;
  int fd_ = -1;
  State state_ = State::Idle;
  std::chrono::steady_clock::time_point retryAt_{};
  int backoffMs_ = 250;
  std::string key_;
  std::vector<uint8_t> rx_;
  std::vector<uint8_t> partial_;  // a fragmented message being assembled
  std::deque<std::vector<uint8_t>> inbox_;
  bool loss_ = false;
};

}  // namespace sim
