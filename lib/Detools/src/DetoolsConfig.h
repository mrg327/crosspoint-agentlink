/* The vendored detools with AgentLink's configuration (as the StopWatch builds it): no file IO,
 * heatshrink only (no none, LZMA or CRLE compression), static heatshrink buffers with a 2^11
 * window and a 2^10 lookahead (a patch whose header names other sizes is refused), a 32-byte
 * input buffer (detools sinks one byte at a time). Only detools_impl.c and heatshrink_impl.c see
 * these: the decoder's state is opaque outside them (AlPatch.h), so no other unit can disagree
 * about its layout. */
#pragma once

#define DETOOLS_CONFIG_FILE_IO 0
#define DETOOLS_CONFIG_COMPRESSION_NONE 0
#define DETOOLS_CONFIG_COMPRESSION_LZMA 0
#define DETOOLS_CONFIG_COMPRESSION_CRLE 0
#define DETOOLS_CONFIG_COMPRESSION_HEATSHRINK 1
#define HEATSHRINK_DYNAMIC_ALLOC 0
#define HEATSHRINK_STATIC_WINDOW_BITS 11
#define HEATSHRINK_STATIC_LOOKAHEAD_BITS 10
#define HEATSHRINK_STATIC_INPUT_BUFFER_SIZE 32
