"""
PlatformIO pre-build script (agentlink-x4pro): let the app keep a bond when a bonded peer asks to pair.

NimBLE-Arduino's server answers BLE_GAP_EVENT_REPEAT_PAIRING (a Pairing Request from a peer the store
already holds a bond for) by deleting that bond and letting the pairing go on, with no callback to the
app. On the reader that turned any stray Pairing Request from a bonded PC (a connect racing the stale
link after a reset, an OS that pairs on its own) into a passkey screen nobody answers, and the bond
was gone even when the PC still had its keys.

The fix, in NimBLEServer.cpp: before the library deletes the bond it asks
crosspoint_nimble_repeat_pairing() (a weak C function, so a build without it keeps the library's
behaviour). BLE_GAP_REPEAT_PAIRING_IGNORE keeps the bond and drops the request; anything else goes on
as before (the bond is deleted, the pairing continues). src/agentlink/AgentLinkBle.cpp defines it.

Checked against NimBLE-Arduino 2.5.1. An unknown source aborts the build rather than half-patch it.
"""

import argparse
import os
import sys

SOURCE = os.path.join("src", "NimBLEServer.cpp")
MARKER = "CrossPoint (scripts/patch_nimble_repeat_pairing.py)"

DECL_OLD = """static const char*           LOG_TAG = "NimBLEServer";
"""

DECL_NEW = (
    DECL_OLD
    + """
/* %s: the app's say on a repeat pairing (weak: null when the app has none). */
extern "C" int crosspoint_nimble_repeat_pairing(const struct ble_gap_repeat_pairing* rp) __attribute__((weak));
"""
    % MARKER
)

CASE_OLD = """        case BLE_GAP_EVENT_REPEAT_PAIRING: {
            /* We already have a bond with the peer, but it is attempting to
             * establish a new secure link.  This app sacrifices security for
             * convenience: just throw away the old bond and accept the new link.
             */
"""

CASE_NEW = (
    CASE_OLD
    + """
            /* %s: the app may keep the bond and drop the request. */
            if (crosspoint_nimble_repeat_pairing != nullptr &&
                crosspoint_nimble_repeat_pairing(&event->repeat_pairing) == BLE_GAP_REPEAT_PAIRING_IGNORE) {
                return BLE_GAP_REPEAT_PAIRING_IGNORE;
            }
"""
    % MARKER
)

EDITS = (
    ("hook declaration", DECL_OLD, DECL_NEW),
    ("repeat pairing case", CASE_OLD, CASE_NEW),
)


def patch_text(text, path="NimBLEServer.cpp"):
    """The patched source; already patched text comes back unchanged."""
    if MARKER in text:
        for name, _, after in EDITS:
            if after not in text:
                raise RuntimeError("NimBLE repeat pairing patch (%s) is incomplete in %s" % (name, path))
        return text
    for name, before, after in EDITS:
        if text.count(before) != 1:
            raise RuntimeError("NimBLE repeat pairing patch (%s) does not match %s" % (name, path))
        text = text.replace(before, after, 1)
    return text


def patch_library(library_path):
    path = os.path.join(library_path, SOURCE)
    with open(path, "r", encoding="utf-8") as file:
        original = file.read()
    text = patch_text(original, path)
    if text != original:
        with open(path, "w", encoding="utf-8") as file:
            file.write(text)
        print("Patched NimBLE server: the app decides a repeat pairing")
    return True


def patch_nimble(env, require_found=False):
    library_path = os.path.join(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"), "NimBLE-Arduino")
    try:
        patched = os.path.isdir(library_path) and patch_library(library_path)
    except (OSError, RuntimeError) as error:
        sys.stderr.write("ERROR: %s\n" % error)
        raise SystemExit(1)
    if require_found and not patched:
        sys.stderr.write("ERROR: NimBLE-Arduino dependency was not found to patch\n")
        raise SystemExit(1)
    return patched


def patch_nimble_before_link(source, target, env):
    patch_nimble(env, require_found=True)


if "Import" in globals():
    Import("env")  # noqa: F821 (SCons-injected global)
    patch_nimble(env)  # noqa: F821
    env.AddPreAction("$BUILD_DIR/${PROGNAME}.elf", patch_nimble_before_link)  # noqa: F821
elif __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library_path")
    patch_library(parser.parse_args().library_path)
