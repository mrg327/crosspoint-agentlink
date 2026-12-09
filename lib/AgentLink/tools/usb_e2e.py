#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["cbor2>=5.6,<5.10"]
# ///
"""End to end: lib/AgentLink as a USB device on a pseudo-terminal against core's agentlinkd.

The device is tools/pty_device.cpp: the same Link the firmware runs, compiled for the host, with a
pty in place of USB Serial/JTAG. Core's agentlinkd serves it through AGENTLINK_USB_PORT; Claude Code
hooks (core's agentlink-hook) make a session and permission requests. Checks: hello -> welcome ->
snapshot, the session list, a request with its full text through `cmd detail`, a short hold refused
on the device, an approve that reaches the hook as allow, and a deny that reaches it as deny.

    cmake -S lib/AgentLink/test -B build/al && cmake --build build/al
    (cd <core>/daemon && cargo build -p agentlinkd -p agentlink-hook -p agentlink)
    uv run lib/AgentLink/tools/usb_e2e.py --core <core checkout> --device build/al/agentlink_pty_device \
        [--bin <dir holding agentlinkd and agentlink-hook; default <core>/daemon/target/debug>]

Reuses core's harness (daemon/tools/usb_device_e2e.py: start_daemon, Proc) and leaves any running
daemon alone: ours gets a scratch home and is stopped by its PID.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path


class Device:
    """The pty device process: its reports (`STATE` ... `END` blocks) and command replies."""

    def __init__(self, binary: Path) -> None:
        self.p = subprocess.Popen(
            [str(binary)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1
        )
        assert self.p.stdout is not None
        first = self.p.stdout.readline().split()
        if len(first) != 2 or first[0] != "PTY":
            raise SystemExit(f"usb_e2e: device did not report a pty: {first}")
        self.path = first[1]
        self.report: list[str] = []
        self.sent: list[int] = []
        self.texts: list[str] = []
        self.lock = threading.Lock()
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self) -> None:
        assert self.p.stdout is not None
        block: list[str] = []
        for raw in self.p.stdout:
            line = raw.rstrip("\n")
            if line.startswith("SENT "):
                with self.lock:
                    self.sent.append(int(line.split()[1]))
            elif line.startswith("TEXT "):
                with self.lock:
                    self.texts.append(line[5:])
            elif line == "END":
                with self.lock:
                    self.report = block
                block = []
            else:
                block.append(line)

    def command(self, cmd: str, timeout: float = 5) -> int:
        """Send a command line; the envelope id it sent (0 = refused on the device)."""
        with self.lock:
            before = len(self.sent)
        assert self.p.stdin is not None
        self.p.stdin.write(cmd + "\n")
        self.p.stdin.flush()
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            with self.lock:
                if len(self.sent) > before:
                    return self.sent[before]
            time.sleep(0.02)
        raise SystemExit(f"usb_e2e: no reply to {cmd!r}")

    def wait(self, pred, timeout: float) -> dict[str, list[dict[str, str]]] | None:
        """The first report for which `pred(parsed)` holds, or None after `timeout` s."""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            with self.lock:
                rep = list(self.report)
            parsed = parse(rep)
            if parsed and pred(parsed):
                return parsed
            time.sleep(0.05)
        return None

    def stop(self) -> None:
        if self.p.poll() is None:
            self.p.terminate()
            self.p.wait(5)


def parse(lines: list[str]) -> dict[str, list[dict[str, str]]]:
    """`KIND k=v k=v ... text=rest` lines into {KIND: [fields]}; `text=`, `title=`, `msg=` and `body=` keep spaces."""
    out: dict[str, list[dict[str, str]]] = {}
    for line in lines:
        kind, _, rest = line.partition(" ")
        fields: dict[str, str] = {}
        tail = None
        for key in ("title=", "msg=", "body="):
            at = rest.find(key)
            if at >= 0:
                tail = rest[at:]
                rest = rest[:at]
                break
        for part in rest.split():
            k, _, v = part.partition("=")
            fields[k] = v
        if tail:
            t = tail.split(" text=", 1)
            k, _, v = t[0].partition("=")
            fields[k] = v
            if len(t) == 2:
                fields["text"] = t[1]
        out.setdefault(kind, []).append(fields)
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--core", required=True, type=Path, help="core agentlink checkout (for its harness)")
    ap.add_argument("--device", required=True, type=Path, help="the agentlink_pty_device binary")
    ap.add_argument("--bin", type=Path, help="dir with agentlinkd and agentlink-hook")
    args = ap.parse_args()
    core = args.core.resolve()
    sys.path.insert(0, str(core / "daemon" / "tools"))
    import usb_device_e2e as harness  # core's harness: start_daemon, Proc

    if args.bin:
        harness.BIN = args.bin.resolve()
    ok = True

    def check(name: str, cond: object) -> None:
        nonlocal ok
        print(("PASS " if cond else "FAIL ") + name, flush=True)
        ok &= bool(cond)

    dev = Device(args.device.resolve())
    daemon, env = harness.start_daemon(dev.path, harness.BIN / "agentlinkd")
    env["CLAUDE_CONFIG_DIR"] = tempfile.mkdtemp(prefix="alc", dir="/tmp")
    project = tempfile.mkdtemp(prefix="alp", dir="/tmp")

    def hook(event: str, payload: dict[str, object]) -> subprocess.Popen[str]:
        payload.update(session_id="e2e-reader", cwd=project, hook_event_name=event)
        p = subprocess.Popen(
            [str(harness.BIN / "agentlink-hook"), "claude", event],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            text=True,
            env=env,
            cwd=project,
        )
        assert p.stdin is not None
        p.stdin.write(json.dumps(payload))
        p.stdin.close()
        return p

    def decision(p: subprocess.Popen[str]) -> str:
        p.wait(20)
        out = p.stdout.read() if p.stdout else ""
        return json.loads(out or "{}").get("hookSpecificOutput", {}).get("decision", {}).get("behavior", "")

    def attention(rep):
        return (rep.get("ATTENTION") or [None])[0]

    try:
        check("agentlinkd opens the pty", daemon.saw(f"usb: opened {dev.path}", 20))
        rep = dev.wait(lambda r: "linked" in r["STATE"][0], 15)
        check("hello -> welcome: the device is linked", rep is not None)
        check("core serves the desk device itself", daemon.saw("served by core", 5))

        hook("SessionStart", {}).wait(10)
        rep = dev.wait(lambda r: len(r.get("SESSION", [])) >= 1, 10)
        check("the session list shows the new session", rep is not None and len(rep.get("SESSION", [])) == 1)
        if rep:
            print("    ", rep["SESSION"][0])

        long_cmd = "npm test -- --runInBand " + "x" * 300
        asked = hook(
            "PermissionRequest",
            {"tool_name": "Bash", "tool_input": {"command": long_cmd}, "permission_mode": "default"},
        )
        rep = dev.wait(lambda r: attention(r) is not None, 10)
        att = attention(rep) if rep else None
        check("the request arrives", att is not None)
        rid = int(att["rid"]) if att else 0
        if att:
            print("    ", att)
        check("it offers approve (acts bit 0)", att is not None and int(att["acts"]) & 1)

        dev.command(f"detail {rid}")
        rep = dev.wait(lambda r: "DETAIL" in r and r["DETAIL"][0].get("done") == "1", 10)
        det = rep["DETAIL"][0] if rep else {}
        check("cmd detail fetches the full text", int(det.get("len", 0)) >= len(long_cmd))

        check("a 400 ms hold is refused on the device", dev.command(f"approve {rid} 400") == 0)
        sent = dev.command(f"approve {rid} 1200")
        check("a 1200 ms hold is sent", sent != 0)
        rep = dev.wait(lambda r: "RESULT" in r and r["RESULT"][0].get("re") == str(sent), 10)
        check("the daemon accepts it", rep is not None and rep["RESULT"][0].get("ok") == "1")
        check("the hook receives allow", decision(asked) == "allow")
        rep = dev.wait(lambda r: attention(r) is None, 10)
        check("the request is cleared on the device", rep is not None)

        asked = hook(
            "PermissionRequest",
            {"tool_name": "Bash", "tool_input": {"command": "rm -rf build"}, "permission_mode": "default"},
        )
        rep = dev.wait(lambda r: attention(r) is not None and int(attention(r)["rid"]) != rid, 10)
        att2 = attention(rep) if rep else None
        check("a second request arrives", att2 is not None)
        sent = dev.command(f"deny {att2['rid']}") if att2 else 0
        check("deny is sent", sent != 0)
        check("the hook receives deny", decision(asked) == "deny")

        # A review body (proto 0.30): an edit's diff, fetched with cmd review and compared with what the
        # hook sent.
        rep = dev.wait(lambda r: "linked" in r["STATE"][0], 2)
        minor = int(rep["STATE"][0].get("minor", "0")) if rep else 0
        asked = hook(
            "PermissionRequest",
            {
                "tool_name": "Edit",
                "tool_input": {"file_path": "src/a.rs", "old_string": "let a = 1;", "new_string": "let a = 2;\nlet b = 3;"},
                "permission_mode": "default",
            },
        )
        rep = dev.wait(lambda r: attention(r) is not None and attention(r).get("rv", "0") != "0", 10)
        att3 = attention(rep) if rep else None
        if minor >= 30:
            check("an edit request carries rv 1 with its counts", att3 is not None and att3["rv"] == "1"
                  and att3["la"] == "2" and att3["lr"] == "1")
            rid3 = att3["rid"] if att3 else "0"
            dev.command(f"review {rid3}")
            rep = dev.wait(lambda r: "REVIEW" in r, 10)
            body = rep["REVIEW"][0].get("body", "").replace("\\n", "\n") if rep else ""
            want = "src/a.rs\n@\n-let a = 1;\n+let a = 2;\n+let b = 3;\n"
            check("cmd review fetches the diff the hook sent", body == want)
            if body != want:
                print("     got", repr(body))
            check("its length is rl", att3 is not None and len(body.encode()) == int(att3["rl"]))
            dev.command(f"deny {rid3}")
        else:
            print(f"SKIP review body: the daemon speaks 0.{minor}")
            atts = rep.get("ATTENTION") if rep else None
            if atts:
                dev.command(f"deny {atts[0]['rid']}")
        decision(asked)

        # Liveness: the daemon pings every 5 s and the device answers; it stays linked past 12 s.
        time.sleep(13)
        rep = dev.wait(lambda r: "linked" in r["STATE"][0], 2)
        check("still linked after 13 s (pings answered)", rep is not None)
    finally:
        daemon.stop()
        dev.stop()
    if not ok:
        print("daemon log:", *daemon.lines[-40:], sep="\n    ")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
