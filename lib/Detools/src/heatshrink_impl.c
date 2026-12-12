/* Compiles the vendored heatshrink decoder with AgentLink's configuration. The include order is
 * load-bearing (the config defines must be seen first). */
// clang-format off
#include "DetoolsConfig.h"

#include "../third_party/heatshrink_decoder.c"
// clang-format on
