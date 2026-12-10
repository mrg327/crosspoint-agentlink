#!/usr/bin/env python3
"""Draws Folio's exploration sheets: the pet and the icon directions of REFINE.md 4 and 5.

    python3 lib/AgentUi/tools/explore.py [docs/agentlink/overhaul/preview]
    python3 lib/AgentUi/tools/explore.py pairs <scene>... [--out DIR] [--base COMMIT]

The first form writes pet-direction-{a,b,c,d}.png and icon-direction-{1,2,3}.png. Nothing here is
linked into the firmware: the sheets are pictures to choose from. The chosen directions are built
into scripts/gen_agent_glyphs.py; the others stay here. Each pet sheet ends with the pet at home:
in Home's agents zone (434 x 184) beside a name and a title set in the repo's fonts.

The second form writes pair-<scene>.png for each scene: its picture at the first pass's last
commit (ad8123fe, read with git show) beside today's in docs/agentlink/overhaul/preview, so a
stream can show what it changed. A scene new since then has an empty left side.

Every shape is on the glyph generator's 24-unit grid. Pets are drawn at 96 px, icons at 24, 32
and 48 px, each enlarged so one panel pixel is a block you can count.
"""

import importlib.util
import io
import math
import os
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFont

import svgline

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
LUCIDE = os.path.join(HERE, "lucide")
FONTS = os.path.join(ROOT, "lib", "EpdFont", "builtinFonts", "source")
FONT_FILE = os.path.join(FONTS, "Ubuntu", "UbuntuSans-SemiBold.ttf")
PREVIEW = os.path.join(ROOT, "docs", "agentlink", "overhaul", "preview")
BASE = "ad8123fe"  # the first pass's last commit

_spec = importlib.util.spec_from_file_location("gen_agent_glyphs", os.path.join(ROOT, "scripts", "gen_agent_glyphs.py"))
gen = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(gen)

disc, ring, seg, poly, union, minus = gen.disc, gen.ring, gen.seg, gen.poly, gen.union, gen.minus
ellipse, arc_up, arc_down, fill_poly, box_fill, rotate = (
    gen.ellipse,
    gen.arc_up,
    gen.arc_down,
    gen.fill_poly,
    gen.box_fill,
    gen.rotate,
)
round_rect_stroke = gen.round_rect_stroke

MOODS = ["asleep", "happy", "busy", "alert", "sad"]
# A mood's mark is the state glyph the Deck draws for the same thing: one vocabulary.
MOOD_STATE = {"asleep": None, "happy": "done", "busy": "work", "alert": "wait", "sad": "error"}


# ------------------------------------------------------------------------------------- shapes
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


def round_rect(x0, y0, w, h, r):
    cx, cy, hx, hy = x0 + w / 2, y0 + h / 2, w / 2 - r, h / 2 - r

    def f(x, y):
        qx, qy = abs(x - cx) - hx, abs(y - cy) - hy
        return math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) <= r

    return f


# ------------------------------------------------------------- A: Blot II, the refined ink drop
# One body per life stage and one face per mood. The face is a second mask drawn in white over the
# body, so five moods cost five small masks and a stage costs one body (REFINE.md 5.1).
EYE_L, EYE_R, EYE_Y = 8.8, 15.2, 14.6
BELLY = ellipse(12, 15.4, 7.8, 6.9)
TIP = chain((12, 14.8, 7.2), (12.3, 10.6, 4.7), (12.9, 7.6, 2.8), (13.9, 5.0, 1.5), (14.9, 3.2, 0.8))
FEET = union(ellipse(8.6, 22.5, 2.0, 1.0), ellipse(15.4, 22.5, 2.0, 1.0))
BLOT_BODY = {
    1: union(
        ellipse(12, 16.0, 7.4, 6.5), chain((12, 15.6, 6.2), (12.2, 11.4, 3.0), (12.7, 8.6, 1.0))
    ),  # a droplet: no feet yet
    2: union(BELLY, TIP, FEET),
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


BLOT_FACE = {
    "asleep": union(_lid(EYE_L, False), _lid(EYE_R, False)),
    "happy": union(_lid(EYE_L, True), _lid(EYE_R, True), arc_down(12, 17.6, 1.9, 1.0)),
    "busy": union(_eye(EYE_L, 2.4, 1.2, 0.9, 0.5), _eye(EYE_R, 2.4, 1.2, 0.9, 0.5), seg(10.9, 18.9, 13.1, 18.9, 0.9)),
    "alert": union(_eye(EYE_L, 2.9, 1.0), _eye(EYE_R, 2.9, 1.0), disc(12, 19.2, 0.95)),
    "sad": union(_brow_eye(EYE_L, 1), _brow_eye(EYE_R, -1), arc_up(12, 20.0, 1.8, 0.9)),
    # The first paint after the reader wakes: one eye open, a yawn.
    "waking": union(_eye(EYE_L, 2.4, 1.2, 0.3, 0.2), _lid(EYE_R, False), ellipse(12, 19.0, 1.2, 1.5)),
}


def blot(stage, mood):
    return minus(BLOT_BODY[stage], BLOT_FACE[mood])


# ------------------------------------------------------------------ B: Leaf, the page creature
LINE = 1.0  # 4 px at 96 px: the heavy stroke
LEAF_EYE_Y = 12.2
LEAF_LEGS = union(
    seg(9.0, 20.6, 9.0, 22.6, LINE),
    seg(15.0, 20.6, 15.0, 22.6, LINE),
    seg(7.8, 22.8, 9.4, 22.8, LINE),
    seg(13.8, 22.8, 15.4, 22.8, LINE),
)


def _sheet(fold=5.0, flag=False, torn=False):
    x0, x1, y0, y1 = 5.0, 19.0, 2.6, 20.6
    edge = [(x0, y0), (x1 - fold, y0), (x1, y0 + fold)]
    edge += [(x1, 13.2), (17.4, 14.4), (x1, 15.8)] if torn else []
    edge += [(x1, y1), (x0, y1), (x0, y0)]
    ear = [(x1 - fold, y0), (x1 - fold, y0 + fold), (x1, y0 + fold)]
    return union(poly(edge, LINE), fill_poly(ear) if flag else poly(ear, LINE), LEAF_LEGS)


def _dot_eyes(dy=0.0, r=1.05, dx=0.0):
    return union(disc(9.4 + dx, LEAF_EYE_Y + dy, r), disc(14.6 + dx, LEAF_EYE_Y + dy, r))


def _ring_eye(cx):
    return union(ring(cx, LEAF_EYE_Y, 1.5, 0.8), disc(cx, LEAF_EYE_Y, 0.55))


LEAF = {
    "asleep": union(_sheet(fold=8.0), arc_down(9.4, 14.2, 1.3, 0.9), arc_down(14.6, 14.2, 1.3, 0.9)),
    "happy": union(_sheet(), arc_up(9.4, 12.8, 1.3, 0.9), arc_up(14.6, 12.8, 1.3, 0.9), arc_down(12, 14.8, 1.7, 0.9)),
    # At work the page fills with lines.
    "busy": union(
        _sheet(),
        _dot_eyes(-1.2, dx=0.4),
        seg(7.6, 14.4, 16.4, 14.4, 0.9),
        seg(7.6, 16.4, 16.4, 16.4, 0.9),
        seg(7.6, 18.4, 12.4, 18.4, 0.9),
    ),
    # The folded corner turns black: a flag.
    "alert": union(_sheet(flag=True), _ring_eye(9.4), _ring_eye(14.6), disc(12, 16.4, 0.8)),
    # A tear in the edge.
    "sad": union(
        _sheet(torn=True),
        _dot_eyes(0.4, 1.0),
        seg(7.6, LEAF_EYE_Y - 1.2, 10.4, LEAF_EYE_Y - 2.2, 0.8),
        seg(16.4, LEAF_EYE_Y - 1.2, 13.6, LEAF_EYE_Y - 2.2, 0.8),
        arc_up(12, 17.2, 1.6, 0.9),
    ),
}

# --------------------------------------------------------------- C: Tassel, the bookmark sprite
# A ribbon that hangs from the rule above it. Its length and its tail are the mood.
TASSEL_EYE_Y = 8.2


def _ribbon(length, spread=0.0, skew=0.0, notch=3.4, frayed=False):
    x0, x1, b = 7.4, 16.6, length
    if frayed:
        tail = [
            (x1, b - 1.4),
            (14.6, b - notch + 0.6),
            (13.4, b + 0.4),
            (12, b - notch),
            (10.2, b - 0.6),
            (9.2, b - notch + 0.8),
            (x0, b - 2.4),
        ]
    else:
        tail = [(x1 + skew + spread, b), (12 + skew, b - notch), (x0 + skew - spread, b)]
    return fill_poly([(x0, 0), (x1, 0)] + tail)


def _eyes_at(y, r, pupil, dx=0.0, dy=0.0, left=10.0, right=14.0):
    return [minus(disc(cx, y, r), disc(cx + dx, y + dy, pupil)) for cx in (left, right)]


TASSEL = {
    "asleep": minus(_ribbon(13.0, notch=2.4), arc_down(10.0, 6.2, 1.3, 0.9), arc_down(14.0, 6.2, 1.3, 0.9)),
    "happy": minus(
        _ribbon(21.5, spread=2.2),
        arc_up(10.0, 8.9, 1.3, 0.9),
        arc_up(14.0, 8.9, 1.3, 0.9),
        arc_down(12, 11.0, 1.5, 0.9),
    ),
    "busy": minus(
        _ribbon(21.0, skew=3.0),
        *_eyes_at(TASSEL_EYE_Y, 1.7, 0.9, 0.6, 0.4, 10.2, 14.2),
        seg(11.4, 12.2, 13.4, 12.2, 0.8),
    ),
    "alert": minus(_ribbon(23.0, notch=4.4), *_eyes_at(TASSEL_EYE_Y, 2.0, 0.8), disc(12, 12.6, 0.8)),
    "sad": minus(
        _ribbon(19.0, frayed=True),
        minus(
            disc(10.0, TASSEL_EYE_Y, 1.7),
            disc(10.1, TASSEL_EYE_Y + 0.7, 0.8),
            lambda x, y: y < TASSEL_EYE_Y - 1.7 + (11.7 - x) * 0.5,
        ),
        minus(
            disc(14.0, TASSEL_EYE_Y, 1.7),
            disc(13.9, TASSEL_EYE_Y + 0.7, 0.8),
            lambda x, y: y < TASSEL_EYE_Y - 1.7 + (x - 12.3) * 0.5,
        ),
        arc_up(12, 13.0, 1.4, 0.8),
    ),
}

# ------------------------------------------------------------------ D: Pot, the ink-pot critter
# A jar of ink: the cork is the mood, the level can rise over the days.
POT_EYE_Y = 17.0
JAR = union(
    round_rect_stroke(4.2, 9.6, 15.6, 12.4, 3.2, LINE),
    seg(9.2, 6.2, 9.2, 9.6, LINE),
    seg(14.8, 6.2, 14.8, 9.6, LINE),
    seg(8.2, 6.0, 15.8, 6.0, LINE),
)
JAR_INSIDE = round_rect(4.6, 10.0, 14.8, 11.6, 2.8)
CORK = box_fill(9.6, 2.6, 14.4, 5.4)


def _pot(level, cork, *extra):
    def ink(x, y):
        return y >= level and JAR_INSIDE(x, y)

    lid = {
        "on": [CORK],
        "tilt": [rotate(CORK, 18, 12, 5.4)],
        "pop": [box_fill(9.6, 0.4, 14.4, 3.0), seg(7.6, 4.6, 8.6, 3.4, 0.8), seg(16.4, 4.6, 15.4, 3.4, 0.8)],
        "off": [],
    }[cork]
    return union(JAR, ink, *lid, *extra)


POT = {
    "asleep": minus(_pot(13.0, "on"), arc_down(9.4, 16.6, 1.4, 0.9), arc_down(14.6, 16.6, 1.4, 0.9)),
    "happy": minus(
        _pot(12.2, "tilt"), arc_up(9.4, 17.6, 1.4, 0.9), arc_up(14.6, 17.6, 1.4, 0.9), arc_down(12, 19.2, 1.5, 0.9)
    ),
    # At work a pen dips in.
    "busy": minus(
        _pot(13.0, "off", seg(20.6, 0.8, 13.2, 11.6, 1.1)),
        *_eyes_at(POT_EYE_Y, 1.8, 0.9, 0.5, -0.5, 9.4, 14.6),
        seg(11.2, 20.2, 12.8, 20.2, 0.8),
    ),
    "alert": minus(_pot(12.6, "pop"), *_eyes_at(POT_EYE_Y, 2.1, 0.8, 0, 0, 9.4, 14.6), disc(12, 20.4, 0.8)),
    # Nearly empty, a drop spilt.
    "sad": union(
        _pot(18.6, "off"),
        disc(9.4, 14.6, 0.9),
        disc(14.6, 14.6, 0.9),
        arc_up(12, 17.8, 1.4, 0.8),
        ellipse(21.6, 22.6, 2.0, 0.7),
    ),
}

# ------------------------------------------------------------------------- icon sample set
# The same sixteen things in every direction: five states, six kinds of request, five objects.
SAMPLES = [
    "idle",
    "work",
    "done",
    "wait",
    "error",
    "run",
    "edit",
    "read",
    "search",
    "question",
    "agent",
    "folder",
    "bell",
    "monitor",
    "keyboard",
    "more",
]
STATES = SAMPLES[:5]
V1 = dict(zip(SAMPLES, SAMPLES), agent="bot", more="other")  # the first pass's names for the same things
CIRCLE = svgline.circle(12, 12, 10)
HALF = [(12 + 10 * math.sin(math.radians(a)), 12 - 10 * math.cos(math.radians(a))) for a in range(0, 181, 6)]
CHECK = [(8.2, 12.3), (10.9, 15.0), (15.8, 9.6)]
BANG = [[(12, 6.8), (12, 12.8)], [(12, 16.6), (12, 16.7)]]
CROSS = [[(8.6, 8.6), (15.4, 15.4)], [(15.4, 8.6), (8.6, 15.4)]]


def lucide(name):
    return svgline.svg_polylines(os.path.join(LUCIDE, name + ".svg"))


def ink_state(name):
    """The state family both recommended directions share: ring, half, ring and check, solid discs.

    Returns (polylines, fills, knockout polylines)."""
    return {
        "idle": ([CIRCLE], [], []),
        "work": ([CIRCLE], [HALF], []),
        "done": ([CIRCLE, CHECK], [], []),
        "wait": ([CIRCLE], [CIRCLE], BANG),
        "error": ([CIRCLE], [CIRCLE], CROSS),
    }[name]


# Direction 2, the house line: the reader's own drawings (Lucide) for every thing, ink for the states.
HOUSE = {
    "run": "terminal",
    "edit": "pencil",
    "read": "file-text",
    "search": "search",
    "question": "circle-question-mark",
    "agent": "bot",
}
HOUSE.update({"folder": "folder", "bell": "bell", "monitor": "monitor", "keyboard": "keyboard", "more": "ellipsis"})


def house(name, px, stroke):
    if name in STATES:
        lines, fills, holes = ink_state(name)
        return svgline.stroke_rows(lines, px, stroke, fills, [(holes, stroke, [])] if holes else [])
    return svgline.stroke_rows(lucide(HOUSE[name]), px, stroke)


# Direction 1, print: sheets, folds and ribbons; straight lines, 45 degree corners, square ends.
SHEET = [[(6, 3), (14, 3), (19, 8), (19, 21), (6, 21), (6, 3)], [(14, 3), (14, 8), (19, 8)]]
TORN = [
    [(6, 3), (14, 3), (19, 8), (19, 19), (16.5, 21.5), (14, 19), (11.5, 21.5), (9, 19), (6, 21.5), (6, 3)],
    SHEET[1],
]
RIBBON = [(7, 2), (17, 2), (17, 22), (12, 17.5), (7, 22), (7, 2)]
PRINT = {
    "idle": (SHEET, [], []),
    "work": (SHEET + [[(9, 12), (16, 12)], [(9, 15), (16, 15)], [(9, 18), (12.5, 18)]], [], []),
    "done": (SHEET + [[(9, 14.5), (11.5, 17), (16, 11.5)]], [], []),
    "wait": ([RIBBON], [RIBBON], [[(12, 5.5), (12, 11)], [(12, 14), (12, 14.1)]]),
    "error": (TORN + [[(10, 10.5), (15, 15.5)], [(15, 10.5), (10, 15.5)]], [], []),
    "run": ([[(5, 7), (11, 12), (5, 17)], [(13, 17), (20, 17)]], [], []),
    "edit": ([[(5, 19), (5, 15.5), (15.5, 5), (19, 8.5), (8.5, 19), (5, 19)], [(13, 7.5), (16.5, 11)]], [], []),
    "read": ([[(12, 7), (4, 5), (4, 18), (12, 20), (20, 18), (20, 5), (12, 7)], [(12, 7), (12, 20)]], [], []),
    "search": ([svgline.circle(10.5, 10.5, 6), [(15, 15), (21, 21)]], [], []),
    "question": (
        [[(7.5, 8.5), (7.5, 4.5), (16.5, 4.5), (16.5, 10), (12, 12.5), (12, 15.5)]],
        [[(10.8, 18.2), (13.2, 18.2), (13.2, 20.6), (10.8, 20.6)]],
        [],
    ),
    "agent": (
        [
            [(6, 8), (18, 8), (20, 10), (20, 19), (4, 19), (4, 10), (6, 8)],
            [(12, 8), (12, 4)],
            [(9, 13), (9, 15)],
            [(15, 13), (15, 15)],
        ],
        [],
        [],
    ),
    "folder": ([[(3, 6), (9, 6), (11, 8.5), (21, 8.5), (21, 19), (3, 19), (3, 6)]], [], []),
    "bell": (
        [
            [(3.5, 17), (6, 17), (6, 10), (9, 6), (15, 6), (18, 10), (18, 17), (20.5, 17), (3.5, 17)],
            [(10.5, 20.5), (13.5, 20.5)],
        ],
        [],
        [],
    ),
    "monitor": ([[(3, 4), (21, 4), (21, 16), (3, 16), (3, 4)], [(12, 16), (12, 20)], [(8, 20), (16, 20)]], [], []),
    "keyboard": (
        [
            [(2, 6), (22, 6), (22, 18), (2, 18), (2, 6)],
            [(6, 10), (7, 10)],
            [(11.5, 10), (12.5, 10)],
            [(17, 10), (18, 10)],
            [(8, 14), (16, 14)],
        ],
        [],
        [],
    ),
    "more": ([], [[(x - 1.2, 10.8), (x + 1.2, 10.8), (x + 1.2, 13.2), (x - 1.2, 13.2)] for x in (5, 12, 19)], []),
}


def printed(name, px, stroke):
    lines, fills, holes = PRINT[name]
    return svgline.stroke_rows(lines, px, stroke, fills, [(holes, stroke, [])] if holes else [], cap="butt")


# Direction 3, ink: the pet's construction. Solid shapes with round corners; the detail is paper.
def _rr(x0, y0, x1, y1, r):
    return svgline.path_polylines(
        f"M{x0 + r} {y0}H{x1 - r}a{r} {r} 0 0 1 {r} {r}V{y1 - r}a{r} {r} 0 0 1 {-r} {r}"
        f"H{x0 + r}a{r} {r} 0 0 1 {-r} {-r}V{y0 + r}a{r} {r} 0 0 1 {r} {-r}z"
    )[0]


BOOK = [(12, 6.5), (4, 4.5), (4, 18), (12, 20), (20, 18), (20, 4.5), (12, 6.5)]
PENCIL = [(4.5, 19.5), (5.5, 15), (15.5, 5), (19, 8.5), (9, 18.5), (4.5, 19.5)]
QUESTION = svgline.path_polylines("M9.09 9a3 3 0 0 1 5.83 1c0 2-3 3-3 3")
FOLDER = lucide("folder")
BELL = lucide("bell")
INK = {
    # (polylines, fills, knockout polylines, knockout fills)
    "idle": ([svgline.circle(12, 12, 8.5)], [], [], []),
    "work": ([CIRCLE], [HALF], [], []),
    "done": ([CIRCLE], [CIRCLE], [CHECK], []),
    "wait": ([CIRCLE], [CIRCLE], BANG, []),
    "error": ([CIRCLE], [CIRCLE], CROSS, []),
    "run": (
        [_rr(3, 4, 21, 20, 3.5)],
        [_rr(3, 4, 21, 20, 3.5)],
        [[(7, 9), (10.5, 12), (7, 15)], [(12.5, 15.5), (17, 15.5)]],
        [],
    ),
    "edit": ([PENCIL], [PENCIL], [[(12.6, 8), (16, 11.4)]], []),
    "read": ([BOOK], [BOOK], [[(12, 7), (12, 19.5)]], []),
    "search": (
        [svgline.circle(10.5, 10.5, 6.5), [(16, 16), (20.5, 20.5)]],
        [svgline.circle(10.5, 10.5, 6.5)],
        [],
        [svgline.circle(10.5, 10.5, 2.6)],
    ),
    "question": ([CIRCLE], [CIRCLE], QUESTION + [[(12, 17), (12, 17.1)]], []),
    "agent": (
        [_rr(4, 8, 20, 20, 3), [(12, 8), (12, 4.5)], svgline.circle(12, 3.6, 0.9)],
        [_rr(4, 8, 20, 20, 3)],
        [],
        [svgline.circle(9, 13.5, 1.6), svgline.circle(15, 13.5, 1.6)],
    ),
    "folder": (FOLDER, FOLDER, [], []),
    "bell": (BELL, [p for p in BELL if p[0] == p[-1] or len(p) > 20], [], []),
    "monitor": (
        [_rr(2, 3, 22, 17, 2.5), [(12, 17), (12, 21)], [(8, 21), (16, 21)]],
        [_rr(2, 3, 22, 17, 2.5)],
        [],
        [_rr(5.5, 6.5, 18.5, 13.5, 0.8)],
    ),
    "keyboard": (
        [_rr(2, 5, 22, 19, 3)],
        [_rr(2, 5, 22, 19, 3)],
        [[(6.5, 10), (6.6, 10)], [(12, 10), (12.1, 10)], [(17.5, 10), (17.6, 10)], [(8, 14.5), (16, 14.5)]],
        [],
    ),
    "more": (
        [svgline.circle(5, 12, 1.4), svgline.circle(12, 12, 1.4), svgline.circle(19, 12, 1.4)],
        [svgline.circle(5, 12, 1.4), svgline.circle(12, 12, 1.4), svgline.circle(19, 12, 1.4)],
        [],
        [],
    ),
}


def inked(name, px, stroke):
    lines, fills, holes, hole_fills = INK[name]
    knock = [(holes, stroke, hole_fills)] if holes or hole_fills else []
    return svgline.stroke_rows(lines, px, stroke, fills, knock)


# ------------------------------------------------------------------------------------ sheets
MARGIN, GAP, CAPTION = 24, 16, 34


def label_font(size=22):
    try:
        return ImageFont.truetype(FONT_FILE, size)
    except OSError:
        return ImageFont.load_default()


def tile(rows, zoom):
    px = len(rows)
    image = Image.new("L", (px, px), 255)
    data = image.load()
    for y in range(px):
        for x in range(px):
            if rows[y][x]:
                data[x, y] = 0
    return image.resize((px * zoom, px * zoom), Image.NEAREST)


def stamp(rows, mark):
    """A copy of a 96 px pet with a 24 px state glyph at its upper left, as a screen composes them."""
    out = [row[:] for row in rows]
    for y, mark_row in enumerate(mark):
        for x, ink in enumerate(mark_row):
            out[2 + y][2 + x] = out[2 + y][2 + x] or ink
    return out


def sheet(path, title, bands):
    """bands: (caption, [(label, PIL tile)]). Tiles of a band share a size."""
    font, small = label_font(26), label_font(20)
    width = max(sum(t.width + GAP for _, t in cells) for _, cells in bands) + 2 * MARGIN
    height = MARGIN + 44 + sum(CAPTION + max(t.height for _, t in cells) + 30 + GAP for _, cells in bands)
    image = Image.new("L", (width, height), 255)
    draw = ImageDraw.Draw(image)
    draw.text((MARGIN, MARGIN - 6), title, fill=0, font=font)
    y = MARGIN + 44
    for caption, cells in bands:
        draw.text((MARGIN, y), caption, fill=96, font=small)
        y += CAPTION
        x, tall = MARGIN, max(t.height for _, t in cells)
        for label, t in cells:
            image.paste(t, (x, y + tall - t.height))
            draw.text((x, y + tall + 4), label, fill=0, font=small)
            x += t.width + GAP
        y += tall + 30 + GAP
    image.save(path)
    print(os.path.relpath(path, ROOT))


# --------------------------------------------------------------------------------- at home
# Home's agents zone (REFINE.md 6.1): 434 x 184 in the column; the pet at 0, 8; the name in Read
# bold at indent 112, the title in Read on the next 40 px line, the other agents as 16 px pips at
# y 128. The faces are the firmware's: Noto Sans 14 pt at 150 dpi (29 px), ascent 32.
ZONE_W, ZONE_H, INDENT_PET, PITCH_READ, ASCENT_READ = 434, 184, 112, 40, 32
READ_PX = round(14 * 150 / 72)


def _read_font(bold):
    name = "NotoSans-Bold.ttf" if bold else "NotoSans-Regular.ttf"
    try:
        return ImageFont.truetype(os.path.join(FONTS, "NotoSans", name), READ_PX)
    except OSError:
        return ImageFont.load_default()


def _paste_rows(image, rows, x0, y0):
    data = image.load()
    for y, row in enumerate(rows):
        for x, ink in enumerate(row):
            if ink:
                data[x0 + x, y0 + y] = 0


def at_home(pet_rows, name, title, pips):
    """The pet in Home's agents zone with a name, a title and the others' pips, at true size."""
    image = Image.new("L", (ZONE_W, ZONE_H), 255)
    _paste_rows(image, pet_rows, 0, 8)
    draw = ImageDraw.Draw(image)
    draw.text((INDENT_PET, 8 + ASCENT_READ), name, fill=0, font=_read_font(True), anchor="ls")
    draw.text((INDENT_PET, 8 + PITCH_READ + ASCENT_READ), title, fill=0, font=_read_font(False), anchor="ls")
    for i, state in enumerate(pips):
        _paste_rows(image, house(state, 16, 2), INDENT_PET + i * 24, 128)
    # One-bit, as the panel shows it, with the zone's edge as a light line of the sheet's own.
    image = image.point(lambda v: 0 if v < 128 else 255)
    ImageDraw.Draw(image).rectangle([0, 0, ZONE_W - 1, ZONE_H - 1], outline=200)
    return image


def home_bands(shapes, marked, marks):
    def pet(mood):
        rows = gen.raster(shapes[mood], 96)
        return stamp(rows, marks[mood]) if marked and marks[mood] else rows

    alert = at_home(pet("alert"), "webapp", "Run shell command", ["work", "work", "done"])
    busy = at_home(pet("busy"), "infra", "Build the release", ["done"])
    return [
        ("At home: Home's agents zone, 434 x 184, true size (alert; busy)", [("", alert), ("", busy)]),
        (
            "At home, twice enlarged",
            [("", alert.resize((ZONE_W * 2, ZONE_H * 2), Image.NEAREST))],
        ),
    ]


def pet_sheets(out):
    marks = {m: house(s, 24, 2) if s else None for m, s in MOOD_STATE.items()}

    def moods(shapes, marked):
        cells = []
        for mood in MOODS:
            rows = gen.raster(shapes[mood], 96)
            if marked and marks[mood]:
                rows = stamp(rows, marks[mood])
            cells.append((mood, tile(rows, 3)))
        return cells

    def true_size(shapes):
        return [("", tile(gen.raster(shapes[mood], 96), 1)) for mood in MOODS]

    blots = {mood: blot(2, mood) for mood in MOODS}
    life = [
        ("days 1 to 6", blot(1, "happy")),
        ("days 7 to 29", blot(2, "happy")),
        ("day 30 on", blot(3, "happy")),
        ("waking", blot(2, "waking")),
        ("day 2, asleep", blot(1, "asleep")),
    ]
    sheet(
        os.path.join(out, "pet-direction-a.png"),
        "A  Blot II, the ink drop refined (recommended)",
        [
            (
                "Five moods. The mark beside him is the state glyph every other screen draws: one vocabulary."
                " 96 px, three times enlarged.",
                moods(blots, True),
            ),
            (
                "He grows with the days you use him, and he wakes when you do. No refresh is spent on either.",
                [(n, tile(gen.raster(f, 96), 3)) for n, f in life],
            ),
            ("True size", true_size(blots)),
        ]
        + home_bands(blots, True, marks),
    )
    others = [
        (
            "b",
            "B  Leaf, the page creature",
            LEAF,
            "A sheet with a folded corner, drawn in the heavy line. At work the page fills;"
            " the corner turns black when you are needed.",
        ),
        (
            "c",
            "C  Tassel, the bookmark sprite",
            TASSEL,
            "A ribbon hanging from the rule above it. Its length and its tail are the mood.",
        ),
        (
            "d",
            "D  Pot, the ink-pot critter",
            POT,
            "A jar of ink. The cork is the mood; the level could rise over the days.",
        ),
    ]
    for key, title, shapes, caption in others:
        sheet(
            os.path.join(out, f"pet-direction-{key}.png"),
            title,
            [(caption + " 96 px, three times enlarged.", moods(shapes, False)), ("True size", true_size(shapes))]
            + home_bands(shapes, False, marks),
        )


def icon_sheets(out):
    own = [
        ("folder", "folder"),
        ("book-open", "book"),
        ("library", "library"),
        ("settings", "settings"),
        ("bluetooth", "bluetooth"),
        ("usb", "usb"),
        ("moon", "sleep"),
        ("rotate-cw", "refresh"),
    ]
    device = [(label, tile(svgline.stroke_rows(lucide(name), 24, 2), 4)) for name, label in own]
    first = [(name, tile(gen.raster(gen.SHAPES[V1[name]], 28), 4)) for name in SAMPLES]
    directions = [
        (
            "1",
            "1  Print: the page's own things",
            printed,
            "Sheets, folds and ribbons. Straight lines, 45 degree corners, square ends.",
        ),
        (
            "2",
            "2  House line: the reader's own drawings, ink for the states (recommended)",
            house,
            "Lucide's grid and round line for every thing, as the reader's menus draw them."
            " The five states stay solid ink.",
        ),
        (
            "3",
            "3  Ink: the pet's construction",
            inked,
            "Solid shapes with round corners. The detail is paper showing through.",
        ),
    ]
    for key, title, draw, caption in directions:
        bands = [
            ("The reader's own icons, for comparison (24 px, four times enlarged)", device),
            ("The first pass (28 px, four times enlarged)", first),
            (
                caption + " 24 px with a 2 px line, four times enlarged.",
                [(n, tile(draw(n, 24, 2), 4)) for n in SAMPLES],
            ),
            ("32 px with a 2 px line, three times enlarged", [(n, tile(draw(n, 32, 2), 3)) for n in SAMPLES]),
            ("48 px with a 4 px line, twice enlarged", [(n, tile(draw(n, 48, 4), 2)) for n in SAMPLES]),
            (
                "The states as 16 px pips, four times enlarged; then every size as the panel shows it",
                [(n, tile(draw(n, 16, 2), 4)) for n in STATES]
                + [
                    ("", tile(draw(n, px, 4 if px == 48 else 2), 1))
                    for px in (16, 24, 32, 48)
                    for n in ("work", "wait", "run", "bell")
                ],
            ),
        ]
        sheet(os.path.join(out, f"icon-direction-{key}.png"), title, bands)


# ------------------------------------------------------------------------------------ pairs
def pair(scene, out, base=BASE):
    """pair-<scene>.png: the scene's picture at `base` beside today's."""
    now_path = os.path.join(PREVIEW, scene + ".png")
    now = Image.open(now_path).convert("L")
    rel = os.path.relpath(now_path, ROOT)
    shown = subprocess.run(["git", "-C", ROOT, "show", f"{base}:{rel}"], capture_output=True, check=False)
    before = Image.open(io.BytesIO(shown.stdout)).convert("L") if shown.returncode == 0 else None
    small = label_font(20)
    w = max(now.width, before.width if before else 0)
    h = max(now.height, before.height if before else 0)
    image = Image.new("L", (2 * w + 3 * MARGIN, h + CAPTION + 2 * MARGIN), 255)
    draw = ImageDraw.Draw(image)
    for i, (caption, picture) in enumerate([(base if before else f"{base}: none", before), ("now", now)]):
        x = MARGIN + i * (w + MARGIN)
        draw.text((x, MARGIN - 4), caption, fill=96, font=small)
        if picture:
            image.paste(picture, (x, MARGIN + CAPTION))
        draw.rectangle([x - 1, MARGIN + CAPTION - 1, x + w, MARGIN + CAPTION + h], outline=160)
    path = os.path.join(out, f"pair-{scene}.png")
    image.save(path, optimize=True)
    print(os.path.relpath(path, ROOT))


def pairs(args):
    out, base, scenes = PREVIEW, BASE, []
    it = iter(args)
    for a in it:
        if a == "--out":
            out = next(it)
        elif a == "--base":
            base = next(it)
        else:
            scenes.append(a)
    if not scenes:
        sys.exit("pairs: name the scenes, as in: explore.py pairs home-request deck-request")
    os.makedirs(out, exist_ok=True)
    for scene in scenes:
        pair(scene, out, base)


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "pairs":
        pairs(sys.argv[2:])
        return
    out = sys.argv[1] if len(sys.argv) > 1 else PREVIEW
    os.makedirs(out, exist_ok=True)
    pet_sheets(out)
    icon_sheets(out)


if __name__ == "__main__":
    main()
