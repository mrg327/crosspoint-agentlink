"""
PlatformIO pre-build script: stop early when the platform's penv core and the platform disagree on
SCons.

Envs with custom_sdkconfig rebuild the Arduino core with a nested `pio run` from the platform's own
penv (~/.platformio/penv). The platform installs that penv with an open-ended "pioarduino>=6.1.19",
which now resolves to 6.2.0. That core wants tool-scons 4.11.1, while platform 55.03.311 pins 4.8.1.
The two reinstall packages/tool-scons over each other, and the running SCons loses its package
mid-build: the link then fails with "No module named 'SCons.Tool.FortranCommon'", minutes in.
CI pins the penv core (.github/workflows/ci.yml, "Pin pioarduino core inside the platform penv");
this script tells a developer host the same fix before the build starts.
See https://github.com/pioarduino/platform-espressif32/issues/529
"""

import json
import os
import re
import subprocess
import sys

Import("env")  # noqa: F821  (PlatformIO injects Import)

FIX = 'uv pip install --python {py} "pioarduino==6.1.19"'


def scons_version(spec):
    """'4.8.1' from a scons URL or from a package version such as 4.40801.0."""
    m = re.search(r"scons(?:-local)?-(\d+\.\d+\.\d+)", spec or "")
    if m:
        return m.group(1)
    m = re.fullmatch(r"~?\^?(\d+)\.(\d)(\d\d)(\d\d)\.0", (spec or "").strip())
    if m:
        return f"{m.group(2)}.{int(m.group(3))}.{int(m.group(4))}"
    return None


def main():
    if not env.GetProjectOption("custom_sdkconfig", "").strip():  # noqa: F821
        return  # no nested core rebuild, no clash
    platform_dir = env.PioPlatform().get_dir()  # noqa: F821
    with open(os.path.join(platform_dir, "platform.json"), encoding="utf-8") as f:
        pkg = json.load(f).get("packages", {}).get("tool-scons", {})
    wanted = scons_version(pkg.get("package-version")) or scons_version(
        pkg.get("version")
    )

    core_dir = env.subst("$PROJECT_CORE_DIR")  # noqa: F821
    bindir = "Scripts" if sys.platform == "win32" else "bin"
    py = os.path.join(
        core_dir, "penv", bindir, "python.exe" if sys.platform == "win32" else "python"
    )
    if not wanted:
        return  # the platform pins no SCons: nothing to compare
    cores = {"running": core_scons(sys.executable, in_process=True)}
    if os.path.isfile(py):
        cores["platform penv"] = core_scons(py)
    for name, core in cores.items():
        if core and core != wanted:
            sys.stderr.write(
                f"\nError: the {name} PlatformIO core uses SCons {core}, but this platform pins SCons {wanted}.\n"
                "The nested core rebuild would delete the running SCons and fail at link "
                "(\"No module named 'SCons.Tool.FortranCommon'\").\n"
                "Pin both cores as in docs/contributing/getting-started.md (First-time toolchain setup); "
                f"for the platform penv:\n  {FIX.format(py=py)}\n\n"
            )
            env.Exit(1)  # noqa: F821


def core_scons(python, in_process=False):
    """The SCons version a PlatformIO core installs; None when it cannot be read."""
    if in_process:
        try:
            from platformio.dependencies import get_core_dependencies

            return scons_version(get_core_dependencies().get("tool-scons"))
        except Exception:  # noqa: BLE001  (a core without this module: no check)
            return None
    try:
        out = subprocess.run(
            [
                python,
                "-c",
                "from platformio.dependencies import get_core_dependencies as g; print(g()['tool-scons'])",
            ],
            capture_output=True,
            text=True,
            timeout=60,
            check=True,
        ).stdout
    except (OSError, subprocess.SubprocessError):
        return None
    return scons_version(out)


main()
