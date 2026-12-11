#!/usr/bin/env python3
"""Print the -D build flags of a PlatformIO env, one per line, for the host simulator.

    python3 sim/tools/pio_flags.py agentlink-x4pro

Reads platformio.ini and the extra_configs it names, expands ${section.key}, and follows
`extends`. The sim compiles with the device's own flags, so its limits and gates match the build.
"""

import configparser
import pathlib
import re
import shlex
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]


def load() -> configparser.RawConfigParser:
    cfg = configparser.RawConfigParser(strict=False, inline_comment_prefixes=(";",))
    cfg.optionxform = str
    cfg.read(ROOT / "platformio.ini")
    extra = cfg.get("platformio", "extra_configs", fallback="")
    for name in re.split(r"[,\s]+", extra.strip()):
        if not name:
            continue
        for path in sorted(ROOT.glob(name)):
            cfg.read(path)
    return cfg


def value(cfg: configparser.RawConfigParser, section: str, key: str, seen: frozenset) -> str:
    if (section, key) in seen:
        raise SystemExit(f"pio_flags: loop at [{section}] {key}")
    seen = seen | {(section, key)}
    if cfg.has_option(section, key):
        raw = cfg.get(section, key)
    elif cfg.has_option(section, "extends"):
        parents = cfg.get(section, "extends").split(",")
        raw = "\n".join(value(cfg, p.strip(), key, seen) for p in parents)
    else:
        return ""
    return re.sub(r"\$\{([^.}]+)\.([^}]+)\}", lambda m: value(cfg, m.group(1), m.group(2), seen), raw)


def main() -> None:
    env = sys.argv[1] if len(sys.argv) > 1 else "agentlink-x4pro"
    cfg = load()
    section = f"env:{env}"
    if not cfg.has_section(section):
        raise SystemExit(f"pio_flags: no [{section}]")
    def flags(key: str) -> list[str]:
        out = []
        for line in value(cfg, section, key, frozenset()).splitlines():
            line = line.split(";", 1)[0].strip()
            out += [t for t in (shlex.split(line) if line else []) if t.startswith("-D")]
        return out

    unflags = set(flags("build_unflags"))
    for tok in flags("build_flags"):
        if tok not in unflags:
            print(tok)


if __name__ == "__main__":
    main()
