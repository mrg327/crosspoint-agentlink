"""
PlatformIO pre-build script (agentlink-x4pro): apply the fork's freeink-sdk patches to the submodule.

freeink-sdk is upstream's (Free-Ink/freeink-sdk); fixes the reader needs before upstream has them
live as patches under patches/freeink-sdk/ and are applied to the submodule's working tree here.
Each patch is applied once: one that already applies in reverse is in place; one that applies
neither way aborts the build rather than build without it (upstream moved: refresh the patch).

0001: Ssd1677Driver::controllerIdle powers the panel's clock and analog supply down (the partial
sequence leaves them on), so idleDisplayWhileAwake() saves power on the X4 Pro (power.md #6).
0002: Uc8279X4Driver::controllerIdle sends POF (paints leave the panel powered), the same for X4 Pros
whose probe promotes the SSD1677 to a UC8279; the next paint's PON brings it back, still a fast DU.
0003: panelPowered() on both drivers and the facade (PON to POF), which the drain log times.
"""

import glob
import os
import subprocess
import sys

Import("env")  # noqa: F821  (PlatformIO)

PROJECT = env["PROJECT_DIR"]  # noqa: F821
SDK = os.path.join(PROJECT, "freeink-sdk")


def git_apply(patch, *args):
    return subprocess.run(["git", "-C", SDK, "apply", *args, patch], capture_output=True, text=True).returncode == 0


for patch in sorted(glob.glob(os.path.join(PROJECT, "patches", "freeink-sdk", "*.patch"))):
    name = os.path.basename(patch)
    if git_apply(patch, "--reverse", "--check"):
        continue
    if git_apply(patch, "--check") and git_apply(patch):
        print(f"Patched freeink-sdk: {name}")
        continue
    sys.stderr.write(f"freeink-sdk patch {name} applies neither way: refresh it against the submodule\n")
    env.Exit(1)  # noqa: F821
