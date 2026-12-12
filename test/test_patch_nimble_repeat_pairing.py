"""scripts/patch_nimble_repeat_pairing.py: the patch, and that it matches the installed NimBLE-Arduino.

The second part needs the NimBLE-Arduino libdep (any `pio run` installs it under .pio/libdeps); it is
skipped without it. Run: python3 -m unittest discover -s test -p 'test_patch_nimble*'
"""

import importlib.util
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts" / "patch_nimble_repeat_pairing.py"
SPEC = importlib.util.spec_from_file_location("patch_nimble_repeat_pairing", SCRIPT)
PATCH = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PATCH)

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
        self.assertEqual(patched.count("crosspoint_nimble_repeat_pairing(&event->repeat_pairing)"), 1)
        self.assertEqual(PATCH.patch_text(patched), patched)

    def test_hook_runs_before_the_bond_is_deleted(self):
        patched = PATCH.patch_text(UNPATCHED + "\n            /* Delete the old bond. */\n")
        self.assertLess(patched.index("BLE_GAP_REPEAT_PAIRING_IGNORE"), patched.index("Delete the old bond"))

    def test_unknown_source_fails(self):
        with self.assertRaises(RuntimeError):
            PATCH.patch_text(UNPATCHED.replace("case BLE_GAP_EVENT_REPEAT_PAIRING", "case REPEAT_PAIRING"))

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


def _server_sources():
    return [p for p in sorted((ROOT / ".pio" / "libdeps").glob("*/NimBLE-Arduino")) if (p / PATCH.SOURCE).is_file()]


@unittest.skipUnless(_server_sources(), "needs the NimBLE-Arduino libdep")
class InstalledSourceTest(unittest.TestCase):
    def test_installed_source_patches(self):
        for library in _server_sources():
            text = (library / PATCH.SOURCE).read_text()
            self.assertIn(PATCH.MARKER, PATCH.patch_text(text, str(library)))


if __name__ == "__main__":
    unittest.main()
