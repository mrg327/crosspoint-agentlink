#!/usr/bin/env python3
"""Fail when a device file changed and its hand-copied sim twin was not reviewed.

Check:  sim/tools/check_twins.py [--twins PATH]
Stamp:  sim/tools/check_twins.py --stamp [sim-file...]   (after reviewing the twin)
"""
import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_MANIFEST = ROOT / "sim" / "app" / "TWINS.json"


def blob_sha(path: Path):
    """Same value as `git hash-object <file>`; None if the file is missing."""
    try:
        data = path.read_bytes()
    except OSError:
        return None
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def git_log(device: str) -> str:
    try:
        out = subprocess.run(
            ["git", "log", "--oneline", "-3", "--", device],
            cwd=ROOT, capture_output=True, text=True, timeout=5,
        ).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return ""
    return out


def load(path: Path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def check(twins) -> int:
    failed = False
    for t in twins:
        for dev in t["device"]:
            old = t["device_sha"].get(dev)
            new = blob_sha(ROOT / dev)
            if new is None:
                failed = True
                print(f"MISSING: {dev}\n  Twin: {t['sim']}\n"
                      "  The device file was deleted or moved. The refactor to shared code may "
                      "have landed: update the twin entry in the manifest, then run --stamp.")
            elif new != old:
                failed = True
                log = git_log(dev)
                print(f"CHANGED: {dev}\n  Review twin: {t['sim']}")
                if log:
                    print("  Recent commits:\n    " + log.replace("\n", "\n    "))
                print("  Then run: sim/tools/check_twins.py --stamp")
    if not failed:
        print(f"twins ok ({len(twins)} twins)")
    return 1 if failed else 0


def stamp(manifest: Path, twins, only) -> int:
    known = {t["sim"] for t in twins}
    for name in only:
        if name not in known:
            print(f"unknown twin: {name}", file=sys.stderr)
            return 2
    for t in twins:
        if only and t["sim"] not in only:
            continue
        for dev in t["device"]:
            new = blob_sha(ROOT / dev)
            if new is None:
                print(f"MISSING: {dev} (fix the manifest first)", file=sys.stderr)
                return 1
            old = t["device_sha"].get(dev)
            t["device_sha"][dev] = new
            change = "unchanged" if old == new else "%s -> %s" % ((old or "none")[:10], new[:10])
            print(f"{dev}: {change}")
    with open(manifest, "w", encoding="utf-8") as f:
        json.dump(twins, f, indent=2)
        f.write("\n")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("--twins", type=Path, default=DEFAULT_MANIFEST, help="manifest path")
    ap.add_argument("--stamp", action="store_true", help="record current device hashes")
    ap.add_argument("sim_files", nargs="*", help="with --stamp: only these twins")
    args = ap.parse_args()
    twins = load(args.twins)
    if args.stamp:
        return stamp(args.twins, twins, set(args.sim_files))
    return check(twins)


if __name__ == "__main__":
    sys.exit(main())
