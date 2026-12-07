/* Compiles the vendored detools decoder with AgentLink's configuration, and the AlPatch wrapper
 * around it. The include order is load-bearing (the config defines must be seen first). */
// clang-format off
#include "DetoolsConfig.h"

#include "../third_party/detools.c"
// clang-format on

#include "AlPatch.h"

size_t al_patch_state_size(void) { return sizeof(struct detools_apply_patch_t); }

int al_patch_init(void* state, al_patch_read_t read, al_patch_seek_t seek, size_t patchSize, al_patch_write_t write,
                  void* arg) {
  return detools_apply_patch_init((struct detools_apply_patch_t*)state, read, seek, patchSize, write, arg);
}

int al_patch_process(void* state, const uint8_t* patch, size_t len) {
  return detools_apply_patch_process((struct detools_apply_patch_t*)state, patch, len);
}

int al_patch_finalize(void* state) { return detools_apply_patch_finalize((struct detools_apply_patch_t*)state); }
