#include "Vectors.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace sim {

namespace {
struct Vector {
  const char* group;
  const char* path;
  const char* type;
  const char* hex;
};

const Vector VECTORS[] = {
#include "../../lib/AgentLink/test/vectors.inc"
};
}  // namespace

bool unhex(const std::string& hex, std::vector<uint8_t>& out) {
  std::string digits;
  for (const char c : hex) {
    if (isspace(static_cast<unsigned char>(c))) continue;
    if (!isxdigit(static_cast<unsigned char>(c))) return false;
    digits += c;
  }
  if (digits.size() % 2) return false;
  out.clear();
  for (size_t i = 0; i < digits.size(); i += 2) {
    out.push_back(static_cast<uint8_t>(strtol(digits.substr(i, 2).c_str(), nullptr, 16)));
  }
  return true;
}

bool vectorBytes(const std::string& path, std::vector<uint8_t>& out) {
  for (const auto& v : VECTORS) {
    if (path == v.path) return unhex(v.hex, out);
  }
  return false;
}

std::vector<std::string> vectorPaths() {
  std::vector<std::string> paths;
  for (const auto& v : VECTORS) paths.emplace_back(v.path);
  return paths;
}

}  // namespace sim
