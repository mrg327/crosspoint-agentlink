#pragma once
// ESP32 Preferences (NVS) in memory. One sim process is one device, so the store is per process and
// starts empty, as on a freshly flashed device.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

class Preferences {
 public:
  bool begin(const char* name, bool readOnly = false, const char* = nullptr) {
    ns_ = name ? name : "";
    readOnly_ = readOnly;
    return true;
  }
  void end() { ns_.clear(); }
  bool clear() {
    if (readOnly_) return false;
    for (auto it = store().begin(); it != store().end();) {
      it = it->first.rfind(ns_ + '\0', 0) == 0 ? store().erase(it) : std::next(it);
    }
    return true;
  }
  bool remove(const char* key) { return !readOnly_ && store().erase(k(key)) > 0; }
  bool isKey(const char* key) { return store().count(k(key)) > 0; }

  size_t putBool(const char* key, bool v) { return put(key, &v, 1); }
  size_t putUChar(const char* key, uint8_t v) { return put(key, &v, sizeof v); }
  size_t putUShort(const char* key, uint16_t v) { return put(key, &v, sizeof v); }
  size_t putUInt(const char* key, uint32_t v) { return put(key, &v, sizeof v); }
  size_t putULong(const char* key, uint32_t v) { return put(key, &v, sizeof v); }
  size_t putInt(const char* key, int32_t v) { return put(key, &v, sizeof v); }
  size_t putBytes(const char* key, const void* v, size_t n) { return put(key, v, n); }
  size_t putString(const char* key, const char* v) { return put(key, v, strlen(v) + 1); }

  bool getBool(const char* key, bool def = false) { return get<uint8_t>(key, def) != 0; }
  uint8_t getUChar(const char* key, uint8_t def = 0) { return get(key, def); }
  uint16_t getUShort(const char* key, uint16_t def = 0) { return get(key, def); }
  uint32_t getUInt(const char* key, uint32_t def = 0) { return get(key, def); }
  uint32_t getULong(const char* key, uint32_t def = 0) { return get(key, def); }
  int32_t getInt(const char* key, int32_t def = 0) { return get(key, def); }
  size_t getBytesLength(const char* key) {
    auto it = store().find(k(key));
    return it == store().end() ? 0 : it->second.size();
  }
  size_t getBytes(const char* key, void* out, size_t cap) {
    auto it = store().find(k(key));
    if (it == store().end() || it->second.size() > cap) return 0;
    memcpy(out, it->second.data(), it->second.size());
    return it->second.size();
  }

 private:
  static std::map<std::string, std::vector<uint8_t>>& store() {
    static std::map<std::string, std::vector<uint8_t>> s;
    return s;
  }
  std::string k(const char* key) const { return ns_ + '\0' + key; }
  size_t put(const char* key, const void* v, size_t n) {
    if (readOnly_) return 0;
    auto* b = static_cast<const uint8_t*>(v);
    store()[k(key)] = std::vector<uint8_t>(b, b + n);
    return n;
  }
  template <typename T>
  T get(const char* key, T def) {
    auto it = store().find(k(key));
    if (it == store().end() || it->second.size() != sizeof(T)) return def;
    T v;
    memcpy(&v, it->second.data(), sizeof v);
    return v;
  }
  std::string ns_;
  bool readOnly_ = false;
};
