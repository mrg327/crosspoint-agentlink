"""scripts/patch_nimble_bond_store.py: the patch itself, and NimBLE's real bond store built on the host.

The second part needs the NimBLE-Arduino libdep (any `pio run` installs it under .pio/libdeps) and a C
compiler; it is skipped without them. Run: python3 -m unittest discover -s test -p 'test_patch_nimble*'
"""

import importlib.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts" / "patch_nimble_bond_store.py"
SPEC = importlib.util.spec_from_file_location("patch_nimble_bond_store", SCRIPT)
PATCH = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PATCH)

CHECK_DIR = Path(__file__).resolve().parent / "nimble_bond_store"
UNPATCHED = "\n".join(before for _, before, _ in PATCH.EDITS)


class Environment:
    def __init__(self, root, name="active"):
        self.root = root
        self.name = name

    def subst(self, value):
        return {"$PROJECT_LIBDEPS_DIR": str(self.root), "$PIOENV": self.name}[value]


class PatchTextTest(unittest.TestCase):
    def test_patches_once_and_is_idempotent(self):
        patched = PATCH.patch_text(UNPATCHED)
        for _, _, after in PATCH.EDITS:
            self.assertIn(after, patched)
        self.assertEqual(PATCH.patch_text(patched), patched)

    def test_unknown_source_fails(self):
        with self.assertRaises(RuntimeError):
            PATCH.patch_text(UNPATCHED.replace("if (idx == -1) {", "if (idx < 0) {"))

    def test_only_the_active_environment(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name in ("active", "sibling"):
                source = root / name / "NimBLE-Arduino" / PATCH.SOURCE
                source.parent.mkdir(parents=True)
                source.write_text(UNPATCHED)
            self.assertTrue(PATCH.patch_nimble(Environment(root), require_found=True))
            self.assertIn(PATCH.MARKER, (root / "active" / "NimBLE-Arduino" / PATCH.SOURCE).read_text())
            self.assertEqual((root / "sibling" / "NimBLE-Arduino" / PATCH.SOURCE).read_text(), UNPATCHED)


def _nimble_src():
    for library in sorted((ROOT / ".pio" / "libdeps").glob("*/NimBLE-Arduino")):
        if (library / PATCH.SOURCE).is_file():
            return library / "src"
    return None


@unittest.skipUnless(_nimble_src() and shutil.which("cc"), "needs the NimBLE-Arduino libdep and cc")
class HostBondStoreTest(unittest.TestCase):
    def run_store(self, config_text):
        src = _nimble_src()
        store = src / "nimble" / "nimble" / "host" / "store" / "config" / "src"
        with tempfile.TemporaryDirectory() as temp:
            config = Path(temp) / "ble_store_config.c"
            config.write_text(config_text)
            binary = Path(temp) / "bond_store_check"
            subprocess.run(
                ["cc", "-std=gnu11", "-w", "-DESP_PLATFORM", "-I", str(CHECK_DIR / "stub"), "-I", str(src),
                 "-I", str(store), str(CHECK_DIR / "bond_store_check.c"), str(config),
                 str(store / "ble_store_nvs.c"), "-o", str(binary)],
                check=True,
            )
            return subprocess.run([str(binary)], capture_output=True, text=True)

    def source(self):
        return (_nimble_src().parent / PATCH.SOURCE).read_text()

    def test_patched_store_keeps_a_re_pairing(self):
        result = self.run_store(PATCH.patch_text(self.source()))
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_unpatched_store_loses_a_re_pairing(self):
        # The bug itself, so the check above proves the fix: the edits undone if a build applied them.
        text = self.source()
        for _, before, after in PATCH.EDITS:
            text = text.replace(after, before)
        self.assertNotIn(PATCH.MARKER, text)
        result = self.run_store(text)
        self.assertEqual(result.returncode, 1, result.stdout)


if __name__ == "__main__":
    unittest.main()
