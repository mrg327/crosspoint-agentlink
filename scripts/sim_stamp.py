"""build/sim/.green: proof that scripts/check passed for an exact tree (DEV-SIM-01)."""

import hashlib
import json
import os
import subprocess
import tempfile
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STAMP = ROOT / "build" / "sim" / ".green"
SKIP_LOG = ROOT / "build" / "sim" / "gate-skips.log"


def _git(*args, env=None):
    return subprocess.check_output(["git", *args], cwd=ROOT, env=env, text=True).strip()


def head():
    return _git("rev-parse", "HEAD")


def _sdk_patched_paths():
    """Files that the device and sim builds patch in freeink-sdk (patches/freeink-sdk)."""
    paths = set()
    for patch in sorted((ROOT / "patches" / "freeink-sdk").glob("*.patch")):
        for line in patch.read_text(errors="replace").splitlines():
            if line.startswith("+++ b/"):
                paths.add(line[len("+++ b/"):].strip())
    return sorted(paths)


def _extras_digest():
    """Build inputs outside the superproject tree: freeink-sdk working-tree edits and
    platformio.local.ini.

    Files the builds patch themselves are left out, because the patch state changes when a build
    runs; edits to those files are not covered.
    """
    h = hashlib.sha256()
    sdk = ROOT / "freeink-sdk"
    if (sdk / ".git").exists():
        excludes = [f":(exclude){p}" for p in _sdk_patched_paths()]
        h.update(subprocess.check_output(["git", "-C", str(sdk), "diff", "--binary", "HEAD", "--", "."] + excludes))
        untracked = subprocess.check_output(["git", "-C", str(sdk), "ls-files", "-z", "--others",
                                             "--exclude-standard"])
        for name in sorted(n for n in untracked.split(b"\0") if n):
            h.update(name + b"\0")
            h.update((sdk / name.decode()).read_bytes())
    local = ROOT / "platformio.local.ini"
    if local.exists():
        h.update(b"platformio.local.ini\0" + local.read_bytes())
    return h.hexdigest()[:16]


def tree_hash():
    """Tree of HEAD plus every tracked, modified and untracked-not-ignored change, plus
    _extras_digest().

    Uses a throwaway index, so the real index is untouched. Submodules are recorded by
    their checked-out commit.
    """
    with tempfile.TemporaryDirectory(prefix="simtree") as d:
        env = {**os.environ, "GIT_INDEX_FILE": str(Path(d) / "index")}
        _git("read-tree", "HEAD", env=env)
        _git("add", "-A", env=env)
        return _git("write-tree", env=env) + "+" + _extras_digest()


def write_green(mode, tested_head, tested_tree):
    """Stamps the tree that was tested. None when the tree changed during the run."""
    if head() != tested_head or tree_hash() != tested_tree:
        return None
    STAMP.parent.mkdir(parents=True, exist_ok=True)
    data = {"head": tested_head, "tree": tested_tree, "mode": mode,
            "time": datetime.now(timezone.utc).isoformat(timespec="seconds")}
    STAMP.write_text(json.dumps(data) + "\n")
    return data


def read_green():
    try:
        return json.loads(STAMP.read_text())
    except (OSError, ValueError):
        return None


def clear_green():
    STAMP.unlink(missing_ok=True)
