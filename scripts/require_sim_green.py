# PlatformIO pre-script: block uploads unless scripts/check passed for this exact tree.
import getpass
import os
import sys
from datetime import datetime, timezone
from pathlib import Path

try:
    Import("env")  # noqa: F821 - provided by SCons
except NameError:
    env = None  # imported for testing


def is_upload(targets):
    return any(t == "program" or t.startswith("upload") for t in targets)


def gate(project_dir, env_name, targets, environ=os.environ):
    """Returns (allowed, message)."""
    if not is_upload(targets):
        return True, ""
    sys.path.insert(0, str(Path(project_dir) / "scripts"))
    import sim_stamp

    green = sim_stamp.read_green()
    cur_head, cur_tree = sim_stamp.head(), sim_stamp.tree_hash()
    if green and green.get("head") == cur_head and green.get("tree") == cur_tree:
        return True, ""
    if environ.get("SKIP_SIM_GATE") == "1":
        sim_stamp.SKIP_LOG.parent.mkdir(parents=True, exist_ok=True)
        now = datetime.now(timezone.utc).isoformat(timespec="seconds")
        with open(sim_stamp.SKIP_LOG, "a") as f:
            f.write(f"{now} head={cur_head} tree={cur_tree} env={env_name} user={getpass.getuser()}\n")
        return True, "sim gate: SKIP_SIM_GATE=1, uploading without a green sim run (logged)"
    return False, ("sim gate: run scripts/check sim first (no green stamp for this exact tree); "
                   "SKIP_SIM_GATE=1 to override (logged)")


if env is not None:
    ok, msg = gate(env.subst("$PROJECT_DIR"), env.subst("$PIOENV"), COMMAND_LINE_TARGETS)  # noqa: F821
    if msg:
        print(msg, file=sys.stderr)
    if not ok:
        env.Exit(1)
