#!/usr/bin/env python3
"""Draws Folio's glyphs as 1 bpp masks (bit 0 = ink, MSB first, rows padded to bytes).

    python3 scripts/gen_agent_glyphs.py            # writes lib/AgentUi/include/AgentUi/Glyphs.h
    python3 scripts/gen_agent_glyphs.py -          # the same to stdout

The house line (docs/agentlink/overhaul/REFINE.md 4.3, 4.4): every thing and every action is a
Lucide drawing from lib/AgentUi/tools/lucide/, the source of the reader's own menu icons, stroked
by tools/svgline.py with round ends and joins and a line measured in panel pixels: 2 px at every
size up to 36 px, 4 px from 44 px up. The five states are ink: a ring, a ring with its right half
filled, a ring with a check, a solid disc with a paper bang, a solid disc with a paper cross.

Drawn here, not Lucide: the hold marks, the Colophon's dial, the passkey digits and the pet's parts
(three bodies of 96 px, six faces of 48 px; FUN.md). A mask has one colour: the screen picks black
or white when it draws it, so a face is drawn in white over a body. Needs Pillow.
"""

import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
TOOLS = os.path.join(ROOT, "lib", "AgentUi", "tools")
LUCIDE = os.path.join(TOOLS, "lucide")
sys.path.insert(0, TOOLS)

import svgline  # lib/AgentUi/tools, on the path above

SS = 4  # supersampling per axis, for the drawn shapes


def disc(cx, cy, r):
    return lambda x, y: math.hypot(x - cx, y - cy) <= r


def ring(cx, cy, r, w):
    return lambda x, y: abs(math.hypot(x - cx, y - cy) - r) <= w / 2


def ellipse_ring(cx, cy, rx, ry, w):
    # Distance to an ellipse, to first order: the implicit function over its gradient.
    def f(x, y):
        u, v = (x - cx) / rx, (y - cy) / ry
        r = math.hypot(u, v)
        if r == 0:
            return False
        grad = math.hypot(u / rx, v / ry) / r
        return abs(r - 1) / grad <= w / 2

    return f


def seg(ax, ay, bx, by, w):
    def f(x, y):
        vx, vy = bx - ax, by - ay
        t = max(0.0, min(1.0, ((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy)))
        return math.hypot(x - (ax + t * vx), y - (ay + t * vy)) <= w / 2

    return f


def poly(points, w):
    parts = [seg(*points[i], *points[i + 1], w) for i in range(len(points) - 1)]
    return lambda x, y: any(p(x, y) for p in parts)


def rect_stroke(x0, y0, w, h, sw):
    return poly([(x0, y0), (x0 + w, y0), (x0 + w, y0 + h), (x0, y0 + h), (x0, y0)], sw)


def round_rect_stroke(x0, y0, w, h, r, sw):
    # Distance to the outline of a rectangle with corners of radius r.
    cx, cy, hx, hy = x0 + w / 2, y0 + h / 2, w / 2 - r, h / 2 - r

    def f(x, y):
        qx, qy = abs(x - cx) - hx, abs(y - cy) - hy
        outside = math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0)
        return abs(outside - r) <= sw / 2

    return f


def fill_poly(points):
    def f(x, y):
        inside = False
        j = len(points) - 1
        for i in range(len(points)):
            xi, yi = points[i]
            xj, yj = points[j]
            if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
                inside = not inside
            j = i
        return inside

    return f


def rotate(fn, deg, cx=12, cy=12):
    # The shape turned by `deg` degrees clockwise about (cx, cy).
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return lambda x, y: fn(cx + (x - cx) * c + (y - cy) * s, cy - (x - cx) * s + (y - cy) * c)


def box_fill(x0, y0, x1, y1):
    return lambda x, y: x0 <= x <= x1 and y0 <= y <= y1


def union(*fs):
    return lambda x, y: any(f(x, y) for f in fs)


def minus(a, *bs):
    return lambda x, y: a(x, y) and not any(b(x, y) for b in bs)


def arc(cx, cy, r, w, a0, a1):
    # A ring's stroke from a0 to a1 degrees, clockwise from twelve o'clock.
    def f(x, y):
        if abs(math.hypot(x - cx, y - cy) - r) > w / 2:
            return False
        a = math.degrees(math.atan2(x - cx, cy - y)) % 360
        return a0 <= a <= a1

    return f


# Passkey digits: strokes in a 12 x 18 box, so six fit across a portrait screen at 80 px.
DIGIT_W = 2.6
DIGITS = [
    ellipse_ring(12, 12, 5.4, 8.6, DIGIT_W),
    union(poly([(8.6, 6.4), (12.6, 3.4), (12.6, 21)], DIGIT_W), seg(8.4, 21, 16.6, 21, DIGIT_W)),
    poly([(6.8, 7.6), (8.2, 4.8), (12, 3.4), (15.8, 4.8), (17.2, 7.8), (16, 11.2), (6.6, 21), (17.6, 21)], DIGIT_W),
    union(
        poly([(6.8, 5.6), (9.4, 3.6), (13, 3.4), (16.2, 5), (16.8, 8), (15.2, 10.8), (10.6, 11.8)], DIGIT_W),
        poly([(10.6, 11.8), (15.6, 12.8), (17.4, 16.2), (16, 19.8), (12, 21), (8.6, 20.6), (6.6, 19)], DIGIT_W),
    ),
    poly([(14.6, 21), (14.6, 3.4), (6.2, 15.6), (18, 15.6)], DIGIT_W),
    poly(
        [(16.8, 3.6), (8, 3.6), (7.4, 11.2), (11.4, 10), (15.4, 11), (17.4, 14.8), (16.2, 19.4), (12.2, 21), (8.2, 20.4), (6.6, 19)],
        DIGIT_W,
    ),
    union(
        ellipse_ring(12, 15.6, 5.3, 5.2, DIGIT_W),
        poly([(15.6, 4.2), (12.4, 3.4), (9, 4.8), (7.2, 8.6), (6.7, 15.6)], DIGIT_W),
    ),
    poly([(6.4, 3.6), (17.6, 3.6), (10.2, 21)], DIGIT_W),
    union(ellipse_ring(12, 7.6, 4.4, 4.2, DIGIT_W), ellipse_ring(12, 16.2, 5.2, 4.8, DIGIT_W)),
    union(
        ellipse_ring(12, 8.4, 5.3, 5.2, DIGIT_W),
        poly([(17.3, 8.4), (16.8, 15.4), (14.8, 19.4), (11.6, 21), (8.4, 20.2)], DIGIT_W),
    ),
]

# ------------------------------------------------------------------------------- the line
def line_px(px):
    """The house line's width at a size: 2 px up to 36 px, 4 px from 44 px."""
    if 36 < px < 44:
        raise ValueError(f"no line is set for {px} px")
    return 2 if px <= 36 else 4


# Folio's names and the Lucide drawings they are (REFINE.md 4.4).
LUCIDE_NAMES = {
    "run": "terminal",
    "edit": "pencil",
    "read": "file-text",
    "search": "search",
    "web": "globe",
    "agent": "bot",
    "bot": "bot",
    "question": "circle-question-mark",
    "plan": "list-checks",
    "git": "git-branch",
    "tests": "flask-conical",
    "mcp": "plug",
    "other": "ellipsis",
    "more": "ellipsis",
    "check": "check",
    "cross": "x",
    "always": "check-check",
    "plug": "usb",
    "bt": "bluetooth",
    "bt_off": "bluetooth-off",
    "spark": "sparkle",
    "pr": "git-pull-request",
    "clock": "clock",
    "hourglass": "hourglass",
    "folder": "folder",
    "diff": "diff",
    "library": "library",
    "gear": "settings",
    "puzzle": "blocks",
    "gauges": "gauge",
    "update": "download",
    "undo": "undo-2",
    "continue": "play",
    "monitor": "monitor",
    "monitor_off": "monitor-off",
    "monitor_ok": "monitor-check",
    "eye": "eye",
    "keyboard": "keyboard",
    "stop": "square",
    "bell": "bell",
    "bell_on": "bell-ring",
    "snooze": "moon",
    "rerun": "rotate-cw",
    "queue": "list-plus",
    "send": "send",
    "back": "chevron-left",
    "next": "chevron-right",
    "accept": "chevrons-right",
    "bolt": "zap",
    "pin": "pin",
    "legend": "info",
    "trail": "waypoints",
    "files": "files",
    "warn": "triangle-alert",
    "bubble": "message-square-text",
    "glow": "sun",
    "transfer": "arrow-up-down",
    "home": "house",
    "book": "book-open",
    "backspace": "delete",
    "commit": "git-commit-horizontal",
}
# First-pass names the table does not list, until their screens are rebuilt (REFINE.md 4.4).
LEFTOVERS = {
    "yes": "check",
    "no": "x",
    "explain": "circle-question-mark",
    "monitor_off_thin": "monitor-off",
    "pin_on": "pin",
}

_svg = {}


def lucide(file):
    if file not in _svg:
        _svg[file] = svgline.svg_polylines(os.path.join(LUCIDE, file + ".svg"))
    return _svg[file]


# ------------------------------------------------------------------------------ the states
# Ink, on the 24-unit grid. At a glance they differ by mass: empty, half, full.
STATES = ["idle", "work", "done", "wait", "error"]
CIRCLE = svgline.circle(12, 12, 10)
HALF = [(12 + 10 * math.sin(math.radians(a)), 12 - 10 * math.cos(math.radians(a))) for a in range(0, 181, 6)]
CHECK = [(8.2, 12.3), (10.9, 15.0), (15.8, 9.6)]
BANG = [[(12, 6.8), (12, 12.8)], [(12, 16.6), (12, 16.7)]]
CROSS = [[(8.6, 8.6), (15.4, 15.4)], [(15.4, 8.6), (8.6, 15.4)]]


def ink_state(name):
    """A state as (polylines, fills, knockout polylines): ring, half, ring and check, solid discs."""
    return {
        "idle": ([CIRCLE], [], []),
        "work": ([CIRCLE], [HALF], []),
        "done": ([CIRCLE, CHECK], [], []),
        "wait": ([CIRCLE], [CIRCLE], BANG),
        "error": ([CIRCLE], [CIRCLE], CROSS),
    }[name]


def state_rows(name, px):
    lines, fills, holes = ink_state(name)
    stroke = line_px(px)
    return svgline.stroke_rows(lines, px, stroke, fills, [(holes, stroke, [])] if holes else [])


def raster(fn, px):
    k = 24.0 / px
    rows = []
    for y in range(px):
        row = []
        for x in range(px):
            hits = sum(fn((x + (i + 0.5) / SS) * k, (y + (j + 0.5) / SS) * k) for i in range(SS) for j in range(SS))
            row.append(hits * 2 >= SS * SS)
        rows.append(row)
    return rows


def pack(rows, px):
    data = []
    for row in rows:
        for xb in range(0, px, 8):
            byte = 0
            for b in range(8):
                ink = xb + b < px and row[xb + b]
                byte |= (0 if ink else 1) << (7 - b)
            data.append(byte)
    return data




# The hold mark (audit P1-8): a ring in the house line with a heavy arc, the part of the hold a
# press must last; two arcs for the longer 1.5 s hold. The ring's width is set in pixels.
def hold(px):
    w = line_px(px) * 24.0 / px
    return union(ring(12, 12, 9, w), arc(12, 12, 8.6, 5, 0, 135))


def hold_long(px):
    w = line_px(px) * 24.0 / px
    return union(ring(12, 12, 9, w), arc(12, 12, 8.6, 5, 0, 110), arc(12, 12, 8.6, 5, 180, 290))


# The Colophon's mark: a dial with the day's spokes.
DIAL = union(
    ring(12, 12, 4.2, 1.8),
    *[
        rotate(seg(12, 5.6 - n, 12, 5.0, 1.8), a)
        for a, n in ((0, 3.6), (45, 1.6), (90, 4.2), (135, 2.4), (180, 1.2), (225, 3.0), (270, 1.8), (315, 4.0))
    ],
)

def fixed(shape):
    """A drawn shape whose strokes are set in units: the same at every size."""
    return lambda px: shape


DRAWN = {
    "hold": hold,
    "hold_long": hold_long,
    "dial": fixed(DIAL),
    **{f"digit{d}_": fixed(shape) for d, shape in enumerate(DIGITS)},
}


# -------------------------------------------------------------------------------- the pet
# Blot II (FUN.md, REFINE.md 5.4): a body for his age and a face for his mood, drawn in white over
# it. On the 24-unit grid of his 96 px box.
def hull(a, b, steps=48):
    """The convex hull of two discs (cx, cy, r): a tapered capsule."""
    (ax, ay, ar), (bx, by, br) = a, b

    def f(x, y):
        for i in range(steps + 1):
            t = i / steps
            if math.hypot(x - (ax + t * (bx - ax)), y - (ay + t * (by - ay))) <= ar + t * (br - ar):
                return True
        return False

    return f


def chain(*discs):
    return union(*[hull(discs[i], discs[i + 1]) for i in range(len(discs) - 1)])


def ellipse(cx, cy, rx, ry):
    return lambda x, y: ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1


def arc_up(cx, cy, r, w):  # the upper half of a ring
    return minus(ring(cx, cy, r, w), lambda x, y: y > cy)


def arc_down(cx, cy, r, w):
    return minus(ring(cx, cy, r, w), lambda x, y: y < cy)


PET = 96
FACE = 48
FACE_AT = (24, 40)  # the face's place in his box, px
EYE_L, EYE_R, EYE_Y = 8.8, 15.2, 14.6
BELLY = ellipse(12, 15.4, 7.8, 6.9)
TIP = chain((12, 14.8, 7.2), (12.3, 10.6, 4.7), (12.9, 7.6, 2.8), (13.9, 5.0, 1.5), (14.9, 3.2, 0.8))
FEET = union(ellipse(8.6, 22.5, 2.0, 1.0), ellipse(15.4, 22.5, 2.0, 1.0))
PET_BODY = {
    # Days 1 to 6: a droplet, no feet yet.
    1: union(ellipse(12, 16.0, 7.4, 6.5), chain((12, 15.6, 6.2), (12.2, 11.4, 3.0), (12.7, 8.6, 1.0))),
    # Days 7 to 29: Blot.
    2: union(BELLY, TIP, FEET),
    # Day 30 on: Blot with a curl at his tip and a drop beside it.
    3: union(
        BELLY,
        TIP,
        FEET,
        chain((14.9, 3.2, 0.9), (16.6, 2.0, 0.9), (18.3, 2.5, 0.9), (18.9, 4.1, 0.85)),
        disc(20.6, 7.6, 1.2),
    ),
}


def _eye(cx, r, pupil, dx=0.0, dy=0.0):
    return minus(disc(cx, EYE_Y, r), disc(cx + dx, EYE_Y + dy, pupil))


def _lid(cx, smiling):
    return (arc_up if smiling else arc_down)(cx, EYE_Y + (0.9 if smiling else -0.5), 1.9, 1.0)


def _brow_eye(cx, inner):  # a half-shut eye, the lid sloping down to the outside
    def lid(x, y):
        outside = cx + 2.4 - x if inner > 0 else x - (cx - 2.4)
        return y < EYE_Y - 2.4 + outside * 0.5

    return minus(disc(cx, EYE_Y, 2.4), disc(cx + 0.2 * inner, EYE_Y + 1.0, 1.1), lid)


# The paper of each face (agentui::Mood's order, then waking).
PET_FACE = {
    "asleep": union(_lid(EYE_L, False), _lid(EYE_R, False)),
    "happy": union(_lid(EYE_L, True), _lid(EYE_R, True), arc_down(12, 17.6, 1.9, 1.0)),
    "busy": union(_eye(EYE_L, 2.4, 1.2, 0.9, 0.5), _eye(EYE_R, 2.4, 1.2, 0.9, 0.5), seg(10.9, 18.9, 13.1, 18.9, 0.9)),
    # Radius 2.8, so the wide eyes stay inside the face's mask.
    "alert": union(_eye(EYE_L, 2.8, 1.0), _eye(EYE_R, 2.8, 1.0), disc(12, 19.2, 0.95)),
    "sad": union(_brow_eye(EYE_L, 1), _brow_eye(EYE_R, -1), arc_up(12, 20.0, 1.8, 0.9)),
    # The first paint after the reader wakes: one eye open, a yawn.
    "waking": union(_eye(EYE_L, 2.4, 1.2, 0.3, 0.2), _lid(EYE_R, False), ellipse(12, 19.0, 1.2, 1.5)),
}


def pet(stage, mood):
    """Blot whole, the face cut out of the body: for the sheets and the small composed mask."""
    return minus(PET_BODY[stage], PET_FACE[mood])


def face_rows(mood):
    """A face as its 48 px mask; fails if the face has ink outside the mask."""
    whole = raster(PET_FACE[mood], PET)
    x0, y0 = FACE_AT
    for y, row in enumerate(whole):
        for x, ink in enumerate(row):
            if ink and not (x0 <= x < x0 + FACE and y0 <= y < y0 + FACE):
                raise SystemExit(f"pet face {mood!r} has ink at ({x}, {y}), outside its {FACE} px mask")
    return [row[x0 : x0 + FACE] for row in whole[y0 : y0 + FACE]]


# ------------------------------------------------------------------------------ the sizes
# (name, size in px). First every size the first-pass screens draw, so no layout moves.
GLYPHS = [
    ("wait", 52),  # tiles
    ("error", 52),
    ("work", 52),
    ("done", 52),
    ("idle", 52),
    ("work", 44),  # session screen state
    ("done", 44),
    ("error", 44),
    ("idle", 44),
    ("wait", 44),
    ("edit", 36),  # session steps beside the last message (72 px tiles)
    ("run", 36),
    ("read", 36),
    ("search", 36),
    ("web", 36),
    ("other", 36),
    ("check", 36),  # answers
    ("cross", 36),
    ("monitor", 28),
    ("monitor_off", 28),
    ("monitor_ok", 120),
    ("monitor_off_thin", 120),
    ("back", 28),
    ("next", 24),
    ("spark", 28),
    ("bt", 28),  # pairing
    ("bt", 96),
    ("bubble", 28),  # the message reader's header
    ("keyboard", 28),  # the keyboard's header
    ("backspace", 30),  # keys
    ("send", 34),
    ("update", 28),  # the Updating screen's header
    ("update", 96),
    ("hourglass", 36),  # an update that timed out
    ("yes", 48),  # quick-reply tiles
    ("no", 48),
    ("continue", 48),
    ("stop", 48),
    ("tests", 48),
    ("commit", 48),
    ("explain", 48),
    ("undo", 48),
    ("bolt", 30),  # the key that shows the tiles
    ("keyboard", 30),  # and the one that shows the keys again
] + [(f"digit{d}_", 80) for d in range(10)]

# Folio's first-pass sizes (PLAN.md 6.4). The Legend shows every glyph at 36 px.
FIRST_STATES = ["wait", "question", "work", "done", "error", "idle"]
KINDS = ["other", "read", "edit", "run", "search", "web", "agent", "question", "plan", "git", "tests", "mcp"]
QUIET = ["monitor", "eye", "keyboard", "stop", "bell", "bell_on", "snooze", "rerun", "queue", "send"]
RAIL = ["back", "plug", "bt", "monitor_off", "pin", "pin_on", "legend", "spark", "bot", "run", "trail"]
SMALL = ["git", "pr", "files", "clock", "hourglass", "rerun", "warn", "folder", "spark", "bot", "bubble", "diff"]
SMALL += ["eye", "tests", "plan", "accept", "bolt"]
FOLIO = (
    [(n, px) for n in FIRST_STATES for px in (52, 44, 36, 28)]
    + [(n, px) for n in KINDS for px in (36, 28, 20)]
    + [("check", 44), ("check", 20), ("cross", 44), ("cross", 20), ("always", 36)]
    + [(n, 36) for n in QUIET]
    + [(n, 28) for n in RAIL]
    + [(n, 20) for n in SMALL]
    + [("next", 28), ("diff", 28)]  # next: the banner; diff: Review's rail
    + [("glow", 28)]  # the Legend's settings row
    + [("pet", 28), ("dial", 28)]  # the Legend's row for Blot (a composed mask until R7) and the Colophon
    + [(n, 36) for n in RAIL + SMALL + ["check", "cross", "always", "folder"]]
    + [("hold", 20), ("hold_long", 20), ("hold", 36), ("hold_long", 36)]  # the hold mark (audit P1-8)
    + [("monitor", 20), ("plug", 20)]  # a refusal "on the PC", a locked rule; the dock without usage
    + [(n, 36) for n in ("library", "gear", "transfer", "puzzle")]  # Home's dock (HOME.md)
    + [("bt_off", 28), ("home", 28), ("read", 96)]  # Bluetooth off; the Legend's Home row; no book yet
    + [("spark", 32)]  # the classic Home's Agents line, at its menu's icon size
)

# The second pass's sizes (REFINE.md 4.4): every name at 24 px; the glyphs of rows, cells and the
# dock at 32; the focal ones at 48; the states also at 16 (the pips) and at every state size.
ROWS = KINDS + ["more", "check", "cross", "always", "monitor", "monitor_ok", "monitor_off", "eye", "keyboard"]
ROWS += ["stop", "bell", "bell_on", "snooze", "rerun", "queue", "send", "back", "next", "accept", "pin", "plug"]
ROWS += ["bt", "bt_off", "trail", "diff", "undo", "continue", "library", "folder", "files", "gear", "puzzle"]
ROWS += ["transfer", "home", "gauges", "legend", "book", "update", "bubble", "glow", "pr", "commit"]
FOCAL = STATES + ["check", "cross", "bt", "bt_off", "monitor_ok", "monitor_off", "update"]
SECOND = (
    [(n, 24) for n in STATES + list(LUCIDE_NAMES)]
    + [(n, 32) for n in STATES + ROWS]
    + [(n, 48) for n in FOCAL]
    + [(n, px) for n in STATES for px in (16, 28, 36, 44, 52)]
    + [("hold", 24), ("hold_long", 24)]  # beside a 24 px notice and in a cell
)
# The pet's parts: three bodies, six faces.
PETS = [(f"pet_body{s}_", PET) for s in PET_BODY] + [(f"pet_{m}", FACE) for m in PET_FACE]

# Sizes no screen draws (the wrap-up of PLAN 12 S8): left out of the header.
DROPPED = [("bubble", 20), ("pin_on", 36)]
for g in FOLIO + SECOND + PETS:
    if g not in GLYPHS and g not in DROPPED:
        GLYPHS.append(g)


def rows_of(name, px):
    """The mask of a (name, size) as rows of booleans."""
    if name in STATES:
        return state_rows(name, px)
    if name in LUCIDE_NAMES or name in LEFTOVERS:
        return svgline.stroke_rows(lucide(LUCIDE_NAMES.get(name) or LEFTOVERS[name]), px, line_px(px))
    if name in DRAWN:
        return raster(DRAWN[name](px), px)
    if name.startswith("pet_body"):
        return raster(PET_BODY[int(name[len("pet_body") : -1])], px)
    if name.startswith("pet_"):
        return face_rows(name[len("pet_") :])
    if name == "pet":
        return raster(pet(2, "happy"), px)
    raise SystemExit(f"no drawing for {name!r}")


HEADER = "lib/AgentUi/include/AgentUi/Glyphs.h"


def render():
    out = [
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "// Generated by scripts/gen_agent_glyphs.py (Lucide drawings: lib/AgentUi/tools/lucide/). Do not edit.",
        "// Masks are inline, so a glyph nobody draws costs no flash and one drawn in many files is kept once.",
        "namespace agentglyph {",
        "",
        "struct Glyph {",
        "  uint8_t size;         // square, px",
        "  const uint8_t* bits;  // bit 0 = ink, MSB first, rows padded to bytes",
        "};",
        "",
        "// clang-format off",
    ]
    for name, px in GLYPHS:
        data = pack(rows_of(name, px), px)
        ident = f"{name}{px}"
        out.append(f"inline constexpr uint8_t {ident}_bits[] = {{")
        for i in range(0, len(data), 18):
            out.append("    " + ", ".join(f"0x{b:02X}" for b in data[i : i + 18]) + ",")
        out.append("};")
        out.append(f"inline constexpr Glyph {ident} = {{{px}, {ident}_bits}};")
    out += ["// clang-format on", "", "}  // namespace agentglyph", ""]
    return "\n".join(out)


def main():
    text = render()
    if len(sys.argv) > 1 and sys.argv[1] == "-":
        sys.stdout.write(text)
        return
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    with open(os.path.join(root, HEADER), "w", encoding="utf-8") as f:
        f.write(text)


if __name__ == "__main__":
    main()
