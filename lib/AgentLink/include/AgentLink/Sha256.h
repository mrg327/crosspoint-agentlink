#pragma once

#include <cstddef>
#include <cstdint>

// SHA-256 (FIPS 180-4), incremental. On the ESP32 it is mbedTLS (the SHA peripheral); on the host a
// portable implementation, so the firmware update's checks run in the host tests.
namespace agentlink {

constexpr size_t SHA256_LEN = 32;

class Sha256 {
 public:
  Sha256();
  ~Sha256();
  Sha256(const Sha256&) = delete;
  Sha256& operator=(const Sha256&) = delete;

  void reset();
  void update(const uint8_t* data, size_t len);
  // Writes the digest; reset() before the next use.
  void finish(uint8_t out[SHA256_LEN]);

  static void digest(const uint8_t* data, size_t len, uint8_t out[SHA256_LEN]);

 private:
#if defined(ESP_PLATFORM)
  void* ctx = nullptr;  // mbedtls_sha256_context, kept out of this header
#else
  void block(const uint8_t* p);
  uint32_t h[8] = {};
  uint8_t buf[64] = {};
  size_t fill = 0;
  uint64_t total = 0;
#endif
};

}  // namespace agentlink
