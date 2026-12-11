#include "ScriptPort.h"

#include <algorithm>

namespace sim {

FrameSink::FrameSink()
    : chunk_(agentlink::MAX_CHUNK), demux_(chunk_.data(), chunk_.size(), line_, sizeof(line_)) {
  demux_.setHandlers(
      [](const uint8_t* payload, size_t len, void* ctx) {
        auto* self = static_cast<FrameSink*>(ctx);
        self->sent_.emplace_back(payload, payload + len);
      },
      nullptr, [](void* ctx) { ++static_cast<FrameSink*>(ctx)->bad_; }, this);
}

void FrameSink::feed(const uint8_t* data, size_t len) { demux_.feed(data, len); }

std::vector<std::vector<uint8_t>> FrameSink::take() {
  std::vector<std::vector<uint8_t>> out;
  out.swap(sent_);
  return out;
}

size_t ScriptPort::read(uint8_t* buf, size_t cap) {
  const size_t n = std::min(cap, in_.size());
  for (size_t i = 0; i < n; ++i) {
    buf[i] = in_.front();
    in_.pop_front();
  }
  return n;
}

void ScriptPort::write(const uint8_t* data, size_t len) { sink_.feed(data, len); }

bool ScriptPort::inject(const std::vector<uint8_t>& envelope) {
  if (envelope.size() > agentlink::MAX_PAYLOAD) return false;
  std::vector<uint8_t> frame(agentlink::MAX_CHUNK + 2);
  const size_t n = agentlink::encodeFrame(envelope.data(), envelope.size(), frame.data(), frame.size());
  if (!n) return false;
  in_.insert(in_.end(), frame.begin(), frame.begin() + n);
  return true;
}

void ScriptPort::injectRaw(const std::vector<uint8_t>& bytes) { in_.insert(in_.end(), bytes.begin(), bytes.end()); }

}  // namespace sim
