# detools patch decoder (vendored)

The decoder side of [detools](https://github.com/eerimoq/detools) 0.53.1 (commit
a7cc5383e60959ba5d3f87da9bd7aa04aa39e3c8, `c/`), copied from the StopWatch's vendored copy
(m5-stopwatch-agentlink `firmware/components/core/third_party/detools`), used by
`lib/AgentLink/src/Ota.cpp` for delta firmware updates (core PROTOCOL.md §6c, ext/fw.cddl
`fw_patch`). Licence BSD-2-Clause (`LICENSE`). The heatshrink decoder comes with detools from
[heatshrink](https://github.com/atomicobject/heatshrink), ISC licence (`LICENSE.heatshrink`).

`third_party/` is upstream as vendored (not reformatted). Its one change: `heatshrink_config.h`
guards the three `HEATSHRINK_STATIC_*` defines with `#ifndef`, so the build can set them.

`src/DetoolsConfig.h` sets the configuration: no file IO; heatshrink only; static buffers, window
2^11, lookahead 2^10 (a patch naming other sizes is refused), input buffer 32 bytes. Only
`src/detools_impl.c` and `src/heatshrink_impl.c` see it. Everything else goes through `AlPatch.h`,
whose decoder state is opaque (`al_patch_state_size()`, about 2.3 KB), so no unit can disagree
about its layout.
