#pragma once

#include <cstddef>
#include <cstdint>

namespace agentlink {

// Finds a short byte string in a stream fed in pieces of any size (Knuth-Morris-Pratt), so a match
// split across two chunks still counts. The firmware update looks for the AgentLink build marker in
// an image as it arrives.
class Needle {
 public:
  static constexpr size_t MAX = 48;
  // `needle` must outlive the scanner; at most MAX bytes are used.
  Needle(const uint8_t* needle, size_t len);

  void feed(const uint8_t* data, size_t len);
  bool found() const { return hit; }
  void reset() {
    matched = 0;
    hit = false;
  }

 private:
  const uint8_t* pat;
  size_t n;
  uint8_t fail[MAX] = {};
  size_t matched = 0;
  bool hit = false;
};

}  // namespace agentlink
