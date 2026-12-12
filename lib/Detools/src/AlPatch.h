/* A detools sequential patch (bsdiff, heatshrink window 11 lookahead 10), applied as it streams in:
 * the delta firmware update's decoder (core ext/fw.cddl fw_patch). A thin wrapper so the decoder's
 * configuration stays inside this library (DetoolsConfig.h). */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The base (the running image) is read where the decoder says; the rebuilt image goes out in
 * order. Each returns 0, or a negative number to stop the patch. */
typedef int (*al_patch_read_t)(void* arg, uint8_t* buf, size_t len);
typedef int (*al_patch_seek_t)(void* arg, int offset);
typedef int (*al_patch_write_t)(void* arg, const uint8_t* buf, size_t len);

/* The decoder's state is this many bytes, in memory the caller provides (aligned like a pointer). */
size_t al_patch_state_size(void);
int al_patch_init(void* state, al_patch_read_t read, al_patch_seek_t seek, size_t patchSize, al_patch_write_t write,
                  void* arg);
/* The next patch bytes, in order: 0 or a negative detools error. */
int al_patch_process(void* state, const uint8_t* patch, size_t len);
/* After the last byte: the rebuilt image's length, or a negative detools error. */
int al_patch_finalize(void* state);

#ifdef __cplusplus
}
#endif
