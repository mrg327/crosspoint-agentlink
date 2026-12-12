"""
PlatformIO pre-build script (agentlink-x4pro): make NimBLE-Arduino's bond store save a re-pairing.

NimBLE's ESP32 NVS store (store/config/src/ble_store_nvs.c) mirrors the RAM bond list to NVS by
comparing entry counts only: RAM longer -> write the last entry, RAM shorter -> delete the stray NVS
entry, equal -> nothing. ble_store_config_write_our_sec/_peer_sec overwrite the entry of a peer that
is already bonded (same address, new keys) in place, so the count stays the same and the new keys
never reach NVS; the next boot loads the old LTK and the reconnect fails (MIC failure, 0x23d).

The fix, in ble_store_config.c: an overwrite first deletes the peer's entry (the count drops, so the
stale NVS entry is erased) and then adds it again (the count grows, so the new one is written). The
same delete-then-write that NimBLE's own ble_restore_*_sec_nvs uses; the NVS keys and record layout
("nimble_bond", our_sec_N / peer_sec_N) do not change, so existing bonds still load.

Checked against NimBLE-Arduino 2.5.1. An unknown source aborts the build rather than half-patch it.
"""

import argparse
import os
import sys

SOURCE = os.path.join("src", "nimble", "nimble", "host", "store", "config", "src", "ble_store_config.c")
MARKER = "CrossPoint (scripts/patch_nimble_bond_store.py)"

OUR_DECL_OLD = """static int
ble_store_config_write_our_sec(const struct ble_store_value_sec *value_sec)
{
"""

OUR_DECL_NEW = """/* %s: defined below, used by ble_store_config_write_our_sec. */
static int
ble_store_config_delete_our_sec(const struct ble_store_key_sec *key_sec);

""" % MARKER + OUR_DECL_OLD


def _find(kind, delete_fn):
    old = """    idx = ble_store_config_find_sec(&key_sec, ble_store_config_%s_secs,
%sble_store_config_num_%s_secs);
    if (idx == -1) {
""" % (kind, " " * (36 if kind == "our" else 33), kind)
    new = old.replace(
        "    if (idx == -1) {\n",
        """    /* %s: an overwrite keeps the count, which is all
     * ble_store_config_persist_%s_secs compares, so the new keys would stay in RAM only. Delete the
     * old entry (erased from NVS) and add the new one as a new bond (written to NVS). */
    if (idx != -1) {
        rc = %s(&key_sec);
        if (rc != 0) {
            return rc;
        }
        idx = -1;
    }
    if (idx == -1) {
"""
        % (MARKER, kind, delete_fn),
        1,
    )
    return old, new


OUR_FIND_OLD, OUR_FIND_NEW = _find("our", "ble_store_config_delete_our_sec")
PEER_FIND_OLD, PEER_FIND_NEW = _find("peer", "ble_store_config_delete_peer_sec")

EDITS = (
    ("our_sec declaration", OUR_DECL_OLD, OUR_DECL_NEW),
    ("our_sec overwrite", OUR_FIND_OLD, OUR_FIND_NEW),
    ("peer_sec overwrite", PEER_FIND_OLD, PEER_FIND_NEW),
)


def patch_text(text, path="ble_store_config.c"):
    """The patched source; already patched text comes back unchanged."""
    if MARKER in text:
        for name, _, after in EDITS:
            if after not in text:
                raise RuntimeError("NimBLE bond store patch (%s) is incomplete in %s" % (name, path))
        return text
    for name, before, after in EDITS:
        if text.count(before) != 1:
            raise RuntimeError("NimBLE bond store patch (%s) does not match %s" % (name, path))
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
        print("Patched NimBLE bond store: re-pairing saved to NVS")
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
