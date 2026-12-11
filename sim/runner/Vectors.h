#pragma once
// The protocol test vectors (lib/AgentLink/test/vectors.inc), by path such as
// "base/attention_ask_questions".

#include <cstdint>
#include <string>
#include <vector>

namespace sim {

// False when no vector has this path.
bool vectorBytes(const std::string& path, std::vector<uint8_t>& out);
std::vector<std::string> vectorPaths();

// "a30006..." (spaces allowed) to bytes; false on a bad digit or odd length.
bool unhex(const std::string& hex, std::vector<uint8_t>& out);

}  // namespace sim
