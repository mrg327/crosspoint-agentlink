#include "AgentLink/Needle.h"

namespace agentlink {

Needle::Needle(const uint8_t* needle, const size_t len) : pat(needle), n(len < MAX ? len : MAX) {
  // fail[i]: the length of the longest proper prefix of pat[0..i] that is also its suffix.
  size_t k = 0;
  for (size_t i = 1; i < n; ++i) {
    while (k > 0 && pat[i] != pat[k]) k = fail[k - 1];
    if (pat[i] == pat[k]) ++k;
    fail[i] = static_cast<uint8_t>(k);
  }
}

void Needle::feed(const uint8_t* data, const size_t len) {
  if (hit || n == 0) {
    hit = hit || n == 0;
    return;
  }
  for (size_t i = 0; i < len; ++i) {
    while (matched > 0 && data[i] != pat[matched]) matched = fail[matched - 1];
    if (data[i] == pat[matched]) ++matched;
    if (matched == n) {
      hit = true;
      return;
    }
  }
}

}  // namespace agentlink
