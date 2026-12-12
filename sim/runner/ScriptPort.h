#pragma once
// Link mode A: the scenario plays the daemon. A byte port like USB CDC: the device's writes are
// COBS frames, decoded here into envelopes the scenario can check; injected envelopes are framed
// the same way and handed to the device on its next read.

#include <AgentLink/Frame.h>
#include <AgentLink/Link.h>

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace sim {

// What the scenario needs from the daemon side of the link: send an envelope, and see what the
// device sent.
class Wire {
 public:
  virtual ~Wire() = default;
  // Queues one envelope (CBOR, without framing) for the device. False when the link cannot do it.
  virtual bool inject(const std::vector<uint8_t>& envelope) = 0;
  // Envelopes the device sent since the last call, in order.
  virtual std::vector<std::vector<uint8_t>> takeSent() = 0;
};

// Decodes the device's byte stream into envelopes (CRC checked; bad frames are counted, not kept).
class FrameSink {
 public:
  FrameSink();
  FrameSink(const FrameSink&) = delete;
  FrameSink& operator=(const FrameSink&) = delete;
  void feed(const uint8_t* data, size_t len);
  std::vector<std::vector<uint8_t>> take();
  size_t badFrames() const { return bad_; }

 private:
  std::vector<uint8_t> chunk_;
  char line_[256];
  agentlink::Demux demux_;
  std::vector<std::vector<uint8_t>> sent_;
  size_t bad_ = 0;
};

class ScriptPort : public agentlink::LinkPort, public Wire {
 public:
  size_t read(uint8_t* buf, size_t cap) override;
  void write(const uint8_t* data, size_t len) override;

  bool inject(const std::vector<uint8_t>& envelope) override;
  // Queues raw bytes as they would come over the wire (already framed, or a text line).
  void injectRaw(const std::vector<uint8_t>& bytes);

  std::vector<std::vector<uint8_t>> takeSent() override { return sink_.take(); }
  size_t badFrames() const { return sink_.badFrames(); }

 private:
  std::deque<uint8_t> in_;
  FrameSink sink_;
};

// Link mode B helper: sits in front of another port (the pty to a real daemon) and records what
// the device writes, so `expect tx` works there too. Injecting is not possible: the daemon talks.
class TapPort : public agentlink::LinkPort, public Wire {
 public:
  explicit TapPort(agentlink::LinkPort& inner) : inner_(inner) {}
  size_t read(uint8_t* buf, size_t cap) override { return inner_.read(buf, cap); }
  void write(const uint8_t* data, size_t len) override {
    sink_.feed(data, len);
    inner_.write(data, len);
  }
  bool messageFramed() const override { return inner_.messageFramed(); }
  bool takeLoss() override { return inner_.takeLoss(); }

  bool inject(const std::vector<uint8_t>&) override { return false; }
  std::vector<std::vector<uint8_t>> takeSent() override { return sink_.take(); }

 private:
  agentlink::LinkPort& inner_;
  FrameSink sink_;
};

}  // namespace sim
