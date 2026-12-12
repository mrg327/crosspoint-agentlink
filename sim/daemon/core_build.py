#!/usr/bin/env python3
"""Build the AgentLink core binaries pinned by lib/AgentLink/CORE_REV for the host simulator.

Usage: core_build.py [REPO_ROOT]   (default: two levels above this file's directory)

Prints the directory holding agentlinkd, agentlink-hook and agentlink as the only line on
stdout; progress goes to stderr. Exits nonzero on failure. Safe to run in parallel.
"""

import fcntl
import glob
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

BINS = ("agentlinkd", "agentlink-hook", "agentlink")
CACHE = Path.home() / ".cache" / "crosspoint-sim"
DEFAULT_REPO = "https://github.com/mrg327/agentlink.git"


def log(msg: str) -> None:
    print(f"core_build: {msg}", file=sys.stderr, flush=True)


def run(cmd: list[str], **kw) -> None:
    # Child stdout must not reach ours: only the bin dir goes there.
    subprocess.run(cmd, check=True, stdout=sys.stderr, **kw)


def has_rev(clone: Path, sha: str) -> bool:
    r = subprocess.run(
        ["git", "-C", str(clone), "cat-file", "-e", f"{sha}^{{commit}}"], capture_output=True
    )
    return r.returncode == 0


def ensure_checkout(sha: str) -> Path:
    clone = CACHE / "agentlink"
    if not clone.exists():
        log("cloning core")
        run(["git", "clone", os.environ.get("AGENTLINK_CORE_REPO", DEFAULT_REPO), str(clone)])
    if not has_rev(clone, sha):
        log(f"fetching {sha[:7]}")
        run(["git", "-C", str(clone), "fetch", "origin"])
        if not has_rev(clone, sha):
            run(["git", "-C", str(clone), "fetch", "origin", sha])
    tree = CACHE / f"core-{sha}"
    if not (tree / ".git").exists():
        log(f"creating worktree {tree.name}")
        run(["git", "-C", str(clone), "worktree", "add", "--detach", str(tree), sha])
    return tree


PTY_FIX = (
    "crate::posix::ioctl::iossiospeed(fd, &(baud_rate as libc::speed_t))?;",
    "let _ = crate::posix::ioctl::iossiospeed(fd, &(baud_rate as libc::speed_t)); // sim: a pty has no baud",
)


def patched_serialport(tree: Path) -> Path:
    """A copy of the serialport crate that opens a pty on macOS.

    Stock serialport sets the baud with the IOSSIOSPEED ioctl, which fails with ENOTTY on a pty, so
    the daemon cannot open the sim's pty. Only the sim's build uses this copy.
    """
    lock = (tree / "daemon" / "Cargo.lock").read_text()
    ver = re.search(r'name = "serialport"\nversion = "([^"]+)"', lock).group(1)
    dest = CACHE / f"serialport-pty-{ver}"
    if not dest.exists():
        run(["cargo", "fetch", "--manifest-path", str(tree / "daemon" / "Cargo.toml")])
        srcs = glob.glob(str(Path.home() / ".cargo" / "registry" / "src" / "*" / f"serialport-{ver}"))
        if not srcs:
            raise OSError(f"serialport {ver} not in the cargo registry")
        shutil.copytree(srcs[0], str(dest) + ".part")
        f = Path(str(dest) + ".part") / "src" / "posix" / "termios.rs"
        text = f.read_text()
        if PTY_FIX[0] not in text:
            raise OSError("serialport source changed; update PTY_FIX")
        f.write_text(text.replace(PTY_FIX[0], PTY_FIX[1]))
        os.rename(str(dest) + ".part", dest)
    return dest


def main() -> int:
    repo = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
    sha = (repo / "lib" / "AgentLink" / "CORE_REV").read_text().strip()
    if len(sha) != 40:
        log(f"CORE_REV must be a full sha, got {sha!r}")
        return 1
    CACHE.mkdir(parents=True, exist_ok=True)
    os.environ["PATH"] = f"{Path.home() / '.cargo' / 'bin'}:{os.environ['PATH']}"
    with open(CACHE / ".build.lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        tree = ensure_checkout(sha)
        target = CACHE / f"target-{sha[:7]}-pty"
        bindir = target / "debug"
        bins = [bindir / b for b in BINS]
        stamp = (tree / ".git").stat().st_mtime
        if all(b.exists() and b.stat().st_mtime > stamp for b in bins):
            log("binaries up to date")
        else:
            log("cargo build")
            env = dict(os.environ, CARGO_TARGET_DIR=str(target))
            sp = patched_serialport(tree)
            run(
                ["cargo", "build", "--config", f'patch.crates-io.serialport.path="{sp}"']
                + [a for b in ("agentlinkd", "agentlink-hook", "agentlink") for a in ("-p", b)],
                cwd=tree / "daemon",
                env=env,
            )
    print(bindir)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (subprocess.CalledProcessError, OSError) as e:
        log(f"failed: {e}")
        sys.exit(1)
