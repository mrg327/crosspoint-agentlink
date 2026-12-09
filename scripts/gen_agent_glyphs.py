#!/usr/bin/env python3
"""Draws the Agents screens' glyphs as 1 bpp masks (bit 0 = ink, MSB first, rows padded to bytes).

    python3 scripts/gen_agent_glyphs.py            # writes lib/AgentUi/include/AgentUi/Glyphs.h
    python3 scripts/gen_agent_glyphs.py -          # the same to stdout

Plain geometry on a 24-unit grid, rasterised at each size a screen uses. A mask has one colour:
the screen picks black or white when it draws it (agentscreens::drawGlyph), so the same "needs
you" disc is white on the black banner and black elsewhere. The shapes match the design canvas.
"""

import math
import os
import sys

SS = 4  # supersampling per axis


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


BANG = union(seg(12, 6.2, 12, 13.2, 2.8), disc(12, 17.4, 1.7))
X_MARK = union(seg(8, 8, 16, 16, 2.6), seg(16, 8, 8, 16, 2.6))
MONITOR = union(rect_stroke(2, 4, 20, 13, 2.2), seg(8, 21, 16, 21, 2.2), seg(12, 17, 12, 21, 2.2))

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

SHAPES = {
    # Session states.
    "wait": minus(disc(12, 12, 11), BANG),
    "error": minus(disc(12, 12, 11), X_MARK),
    "work": union(ring(12, 12, 10, 2.2), lambda x, y: x >= 12 and math.hypot(x - 12, y - 12) <= 10),
    "done": union(ring(12, 12, 10, 2.2), poly([(7.5, 12.5), (10.5, 15.5), (16.5, 9)], 2.4)),
    "idle": ring(12, 12, 10, 2.2),
    # Steps.
    "edit": union(
        poly([(14, 3), (6, 3), (6, 21), (18, 21), (18, 7), (14, 3)], 2),
        poly([(14, 3), (14, 7), (18, 7)], 2),
        seg(9, 13, 15, 13, 2),
        seg(9, 17, 13, 17, 2),
    ),
    "run": union(rect_stroke(2.5, 4.5, 19, 15, 2), poly([(6, 9), (9, 12), (6, 15)], 2), seg(11, 15, 17, 15, 2)),
    "read": union(poly([(12, 6), (3, 4), (3, 18), (12, 20), (21, 18), (21, 4), (12, 6)], 2), seg(12, 6, 12, 20, 2)),
    "search": union(ring(10.5, 10.5, 6.5, 2.2), seg(15.5, 15.5, 20.5, 20.5, 2.8)),
    "web": union(ring(12, 12, 9.5, 2), ellipse_ring(12, 12, 4, 9.5, 2), seg(2.5, 12, 21.5, 12, 2)),
    "other": union(disc(5.5, 12, 2.2), disc(12, 12, 2.2), disc(18.5, 12, 2.2)),
    "question": union(
        ring(12, 12, 10, 2),
        poly([(9, 9.5), (9.6, 7.4), (12, 6.4), (14.4, 7.4), (15, 9.4), (14, 11.2), (12, 12.6), (12, 14.4)], 2.2),
        disc(12, 17.6, 1.5),
    ),
    # Answers.
    "check": poly([(4, 12.5), (9, 17.5), (20, 6.5)], 3),
    "cross": union(seg(6, 6, 18, 18, 3), seg(18, 6, 6, 18, 3)),
    "always": union(poly([(2, 12.5), (6, 16.5), (14, 8.5)], 2.4), poly([(9, 15.5), (10, 16.5), (21, 6)], 2.4)),
    # Chrome.
    "monitor": MONITOR,
    "monitor_off": union(minus(MONITOR, seg(3, 2, 21, 20, 5.5)), seg(3, 2, 21, 20, 2.2)),
    "monitor_ok": union(
        rect_stroke(2, 4, 20, 13, 1.2),
        seg(8, 21, 16, 21, 1.2),
        seg(12, 17, 12, 21, 1.2),
        poly([(8.5, 10.5), (11, 13), (15.5, 8.5)], 1.2),
    ),
    "monitor_off_thin": union(
        minus(
            union(rect_stroke(2, 4, 20, 13, 1.2), seg(8, 21, 16, 21, 1.2), seg(12, 17, 12, 21, 1.2)),
            seg(3, 2, 21, 20, 3.6),
        ),
        seg(3, 2, 21, 20, 1.2),
    ),
    "back": poly([(15, 5), (8, 12), (15, 19)], 2.6),
    "next": poly([(9, 5), (16, 12), (9, 19)], 2.6),
    "spark": fill_poly([(12, 2), (14.8, 9.2), (22, 12), (14.8, 14.8), (12, 22), (9.2, 14.8), (2, 12), (9.2, 9.2)]),
    # Pairing (BLE): the Bluetooth rune, and the passkey's digits.
    "bt": poly([(6.5, 7.5), (17, 16.5), (12, 21), (12, 3), (17, 7.5), (6.5, 16.5)], 2.2),
    # The last message and the keyboard (design canvas frames 9-11).
    "bubble": union(
        poly([(3, 5), (21, 5), (21, 16), (10, 16), (5, 20), (5, 16), (3, 16), (3, 5)], 2.2),
        seg(7, 9, 17, 9, 2),
        seg(7, 12.5, 13, 12.5, 2),
    ),
    "keyboard": union(
        round_rect_stroke(2, 6, 20, 12, 2, 2.2),
        disc(6, 10, 1.2),
        disc(10, 10, 1.2),
        disc(14, 10, 1.2),
        disc(18, 10, 1.2),
        seg(8, 14, 16, 14, 2.4),
    ),
    "backspace": union(
        poly([(8, 5), (21, 5), (21, 19), (8, 19), (2, 12), (8, 5)], 2),
        seg(12, 9, 17, 15, 2),
        seg(17, 9, 12, 15, 2),
    ),
    "send": union(poly([(20, 5), (20, 13), (6, 13)], 2.4), poly([(10, 9), (6, 13), (10, 17)], 2.4)),
    # Firmware update: an arrow down into the device's tray, and the hourglass of a timed-out one.
    "update": union(
        seg(12, 2.5, 12, 14, 2.4),
        poly([(7, 9.5), (12, 14.5), (17, 9.5)], 2.4),
        poly([(3, 14.5), (3, 20.5), (21, 20.5), (21, 14.5)], 2.4),
    ),
    "hourglass": union(
        seg(5.5, 3, 18.5, 3, 2.2),
        seg(5.5, 21, 18.5, 21, 2.2),
        poly([(7.5, 3), (7.5, 6.5), (12, 12), (16.5, 6.5), (16.5, 3)], 2),
        poly([(7.5, 21), (7.5, 17.5), (12, 12), (16.5, 17.5), (16.5, 21)], 2),
        fill_poly([(9, 21), (12, 16.5), (15, 21)]),
    ),
    # Quick-reply tiles on the keyboard: the daemon's glyph ids (core tiles.rs), and the key that
    # swaps the keys for the tiles.
    "yes": poly([(4, 12.5), (9, 17.5), (20, 6.5)], 3),
    "no": union(seg(6, 6, 18, 18, 3), seg(18, 6, 6, 18, 3)),
    "continue": union(fill_poly([(4, 5), (12, 12), (4, 19)]), fill_poly([(12, 5), (20, 12), (12, 19)])),
    "stop": fill_poly([(5, 5), (19, 5), (19, 19), (5, 19)]),
    "tests": union(
        poly([(9, 3), (9, 10), (4, 19.5), (4.5, 21), (19.5, 21), (20, 19.5), (15, 10), (15, 3)], 2.2),
        seg(7.5, 3, 16.5, 3, 2.2),
        fill_poly([(6.6, 15.5), (17.4, 15.5), (19.2, 19.6), (4.8, 19.6)]),
    ),
    "commit": union(ring(12, 12, 4.5, 2.4), seg(1.5, 12, 7.5, 12, 2.4), seg(16.5, 12, 22.5, 12, 2.4)),
    "explain": union(
        poly([(3, 4), (21, 4), (21, 16), (10, 16), (5, 20.5), (5, 16), (3, 16), (3, 4)], 2.2),
        poly([(9.6, 8.4), (10.4, 6.6), (12, 6), (13.6, 6.6), (14.4, 8.2), (13.6, 9.6), (12, 10.6), (12, 11.8)], 2),
        disc(12, 13.8, 1.3),
    ),
    "undo": union(
        poly([(8, 8.5), (15, 8.5), (18.5, 10.5), (20, 14), (18.5, 17.5), (15, 19.5), (8, 19.5)], 2.4),
        poly([(11.5, 4.5), (7, 8.5), (11.5, 12.5)], 2.4),
    ),
    "bolt": fill_poly([(14, 2), (5, 13.5), (11, 13.5), (9, 22), (19, 9.5), (13, 9.5)]),
    **{f"digit{d}_": shape for d, shape in enumerate(DIGITS)},
    # Folio (docs/agentlink/overhaul/PLAN.md, 6.4): call kinds, actions and marks.
    "agent": union(
        disc(5, 12, 3),
        disc(19, 5.5, 3),
        disc(19, 18.5, 3),
        poly([(19, 5.5), (12, 5.5), (5, 12), (12, 18.5), (19, 18.5)], 2.2),
    ),
    "plan": union(
        box_fill(2, 2.5, 8.5, 9),
        rect_stroke(2.8, 10, 5, 5, 1.8),
        rect_stroke(2.8, 17.5, 5, 5, 1.8),
        seg(11.5, 5.8, 22, 5.8, 2.4),
        seg(11.5, 12.5, 22, 12.5, 2.4),
        seg(11.5, 20, 22, 20, 2.4),
    ),
    "git": union(
        seg(7, 5, 7, 19, 2.4),
        disc(7, 4.5, 3),
        disc(7, 19.5, 3),
        poly([(7, 16), (11, 14.5), (15.5, 12), (17.5, 8.5)], 2.4),
        disc(17.5, 6, 3),
    ),
    "mcp": union(
        round_rect_stroke(5.5, 8, 13, 9, 2.5, 2.2),
        seg(9.5, 2, 9.5, 8, 2.4),
        seg(14.5, 2, 14.5, 8, 2.4),
        seg(12, 17, 12, 22.5, 2.4),
    ),
    "trail": union(
        poly([(3.5, 20), (11, 20), (20, 5)], 2),
        disc(3.5, 20, 2.7),
        disc(11, 20, 2.7),
        disc(15.5, 12.5, 2.7),
        minus(disc(20, 5, 3.4), disc(20, 5, 1.6)),
    ),
    "eye": union(
        lambda x, y: y <= 12 and abs(math.hypot(x - 12, y - 20.5) - 12.5) <= 1.4,
        lambda x, y: y >= 12 and abs(math.hypot(x - 12, y - 3.5) - 12.5) <= 1.4,
        disc(12, 12, 4),
    ),
    "bell": union(
        poly([(6, 17), (6, 11), (7.2, 7), (9.6, 4.8), (12, 4.2), (14.4, 4.8), (16.8, 7), (18, 11), (18, 17)], 2.2),
        seg(3.5, 17.5, 20.5, 17.5, 2.2),
        disc(12, 20.8, 2),
        seg(12, 1.5, 12, 4.2, 2),
    ),
    "bell_on": union(
        fill_poly([(6, 17.5), (6, 11), (7.2, 7), (9.6, 4.8), (12, 4.2), (14.4, 4.8), (16.8, 7), (18, 11), (18, 17.5)]),
        seg(3.5, 17.5, 20.5, 17.5, 2.2),
        disc(12, 20.8, 2),
        seg(12, 1.5, 12, 4.2, 2),
    ),
    "snooze": minus(disc(11, 12.5, 9.5), disc(16.5, 8, 8)),
    "pin": rotate(
        union(
            seg(8, 2.5, 16, 2.5, 2.2),
            poly([(9.5, 2.5), (9.5, 9), (7, 13), (17, 13), (14.5, 9), (14.5, 2.5)], 2.2),
            seg(12, 13, 12, 22.5, 2.2),
        ),
        35,
    ),
    "pin_on": rotate(
        union(
            seg(8, 2.5, 16, 2.5, 2.2),
            fill_poly([(8.4, 1.5), (8.4, 9), (5.8, 14), (18.2, 14), (15.6, 9), (15.6, 1.5)]),
            seg(12, 13, 12, 22.5, 2.2),
        ),
        35,
    ),
    "rerun": union(
        minus(ring(12, 13, 8.5, 2.6), lambda x, y: x > 12 and y < 13),
        fill_poly([(10.5, 0.5), (17.5, 4.5), (10.5, 8.5)]),
    ),
    "queue": union(
        seg(10, 5, 22, 5, 2.4),
        seg(4, 12, 22, 12, 2.4),
        seg(4, 19, 22, 19, 2.4),
        seg(1.5, 5, 5, 5, 2.4),
        fill_poly([(4.5, 1.2), (8.5, 5), (4.5, 8.8)]),
    ),
    "legend": union(
        box_fill(3, 3, 10.5, 10.5),
        box_fill(13.5, 3, 21, 10.5),
        box_fill(3, 13.5, 10.5, 21),
        rect_stroke(14.5, 14.5, 5.5, 5.5, 2),
    ),
    "pr": union(
        seg(6, 5, 6, 19, 2.4),
        disc(6, 4.5, 3),
        disc(6, 19.5, 3),
        minus(disc(18, 19.5, 3.2), disc(18, 19.5, 1.4)),
        poly([(18, 16.3), (18, 7.5), (12.5, 7.5)], 2.4),
        fill_poly([(13.5, 3), (9, 7.5), (13.5, 12)]),
    ),
    "files": union(
        minus(rect_stroke(9, 2, 12, 15, 2.2), box_fill(2, 5, 16, 23)),
        rect_stroke(3.5, 7, 12, 15, 2.2),
        seg(6.5, 12, 12.5, 12, 1.8),
        seg(6.5, 16.5, 12.5, 16.5, 1.8),
    ),
    "clock": union(ring(12, 12, 9.8, 2.2), seg(12, 12, 12, 5.5, 2.4), seg(12, 12, 16.5, 14.5, 2.4)),
    "warn": union(
        poly([(12, 2.5), (22, 20.5), (2, 20.5), (12, 2.5)], 2.2),
        seg(12, 9, 12, 14, 2.6),
        disc(12, 17.3, 1.6),
    ),
    "plug": union(
        seg(1.5, 12, 7, 12, 2.6),
        lambda x, y: 7 <= x <= 15.5 and 6.5 <= y <= 17.5,
        seg(15.5, 9, 22, 9, 2.4),
        seg(15.5, 15, 22, 15, 2.4),
    ),
    "folder": poly([(2, 5), (9, 5), (11, 8), (22, 8), (22, 20), (2, 20), (2, 5)], 2.2),
    "bot": union(
        round_rect_stroke(3.5, 8, 17, 13, 3, 2.2),
        disc(9, 14.5, 2),
        disc(15, 14.5, 2),
        seg(12, 4, 12, 8, 2),
        disc(12, 3, 1.8),
    ),
    "diff": union(seg(12, 2.5, 12, 12.5, 2.8), seg(7, 7.5, 17, 7.5, 2.8), seg(7, 18.5, 17, 18.5, 2.8)),
    "accept": union(poly([(4, 5.5), (10.5, 12), (4, 18.5)], 2.6), poly([(12.5, 5.5), (19, 12), (12.5, 18.5)], 2.6)),
    # The frontlight's glow: a disc with eight rays (the Legend's settings row).
    "glow": union(
        disc(12, 12, 4.6),
        *[
            seg(12 + 7.5 * math.cos(a), 12 + 7.5 * math.sin(a), 12 + 10.5 * math.cos(a), 12 + 10.5 * math.sin(a), 2.4)
            for a in [i * math.pi / 4 for i in range(8)]
        ],
    ),
}

# (shape, size in px): only the sizes the screens draw.

# Blot, Folio's creature (docs/agentlink/overhaul/FUN.md): a drop of ink with two eyes. One body, five
# moods. The eyes and mouth are holes in the mask, so the paper shows through.
def ellipse(cx, cy, rx, ry):
    return lambda x, y: ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1


def arc_up(cx, cy, r, w):  # the upper half of a ring
    return minus(ring(cx, cy, r, w), lambda x, y: y > cy)


def arc_down(cx, cy, r, w):
    return minus(ring(cx, cy, r, w), lambda x, y: y < cy)


BLOT_BODY = union(
    ellipse(12, 15, 7.8, 7.2),
    disc(12.2, 10.6, 5.2),
    disc(12.7, 7.9, 3.5),
    disc(13.3, 6.0, 2.4),
    disc(14.0, 4.6, 1.6),
    disc(14.8, 3.6, 1.0),
    ellipse(8.6, 22.3, 2.0, 1.1),
    ellipse(15.4, 22.3, 2.0, 1.1),
)
EYE_L, EYE_R, EYE_Y = 8.9, 15.1, 14.2


def blot(holes, marks):
    return union(minus(BLOT_BODY, *holes), *marks)


def eyes(r, pr, dx=0.0, dy=0.0):
    return [minus(disc(cx, EYE_Y, r), disc(cx + dx, EYE_Y + dy, pr)) for cx in (EYE_L, EYE_R)]


BLOT = {
    # Nothing is happening: eyes shut, two z drifting off.
    "blot_sleep": blot(
        [arc_down(EYE_L, EYE_Y - 0.4, 1.9, 1.0), arc_down(EYE_R, EYE_Y - 0.4, 1.9, 1.0)],
        [
            poly([(2.2, 4.2), (5.6, 4.2), (2.2, 8.0), (5.6, 8.0)], 1.1),
            poly([(6.6, 1.0), (8.8, 1.0), (6.6, 3.4), (8.8, 3.4)], 0.9),
        ],
    ),
    # The day went well: eyes smiling, a smile, a spark.
    "blot_happy": blot(
        [arc_up(EYE_L, EYE_Y + 0.8, 1.9, 1.0), arc_up(EYE_R, EYE_Y + 0.8, 1.9, 1.0), arc_down(12, 17.2, 2.0, 1.0)],
        [seg(4.2, 2.2, 4.2, 7.4, 1.0), seg(1.6, 4.8, 6.8, 4.8, 1.0)],
    ),
    # Agents at work: eyes on the job, three dots of thought.
    "blot_busy": blot(
        eyes(2.4, 1.2, 0.9, 0.5) + [seg(10.8, 18.4, 13.2, 18.4, 0.9)],
        [disc(6.6, 7.0, 0.8), disc(4.6, 4.6, 1.0), disc(2.4, 2.0, 1.2)],
    ),
    # Something waits for you: wide eyes and a bang.
    "blot_alert": blot(
        eyes(2.9, 1.0) + [disc(12, 18.6, 1.0)],
        [seg(4.2, 1.6, 4.2, 6.2, 1.9), disc(4.2, 8.9, 1.2)],
    ),
    # A turn failed: brows down, a frown.
    "blot_sad": blot(
        [
            minus(
                disc(EYE_L, EYE_Y, 2.4),
                disc(EYE_L + 0.2, EYE_Y + 1.0, 1.1),
                lambda x, y: y < EYE_Y - 2.4 + ((EYE_L + 2.4) - x) * 0.5,
            ),
            minus(
                disc(EYE_R, EYE_Y, 2.4),
                disc(EYE_R - 0.2, EYE_Y + 1.0, 1.1),
                lambda x, y: y < EYE_Y - 2.4 + (x - (EYE_R - 2.4)) * 0.5,
            ),
            arc_up(12, 19.6, 1.9, 0.9),
        ],
        [seg(2.6, 2.6, 6.2, 6.2, 1.1), seg(6.2, 2.6, 2.6, 6.2, 1.1)],
    ),
    # The Colophon's mark: a dial with the day's spokes.
    "dial": union(
        ring(12, 12, 4.2, 1.8),
        *[
            rotate(seg(12, 5.6 - n, 12, 5.0, 1.8), a)
            for a, n in ((0, 3.6), (45, 1.6), (90, 4.2), (135, 2.4), (180, 1.2), (225, 3.0), (270, 1.8), (315, 4.0))
        ],
    ),
}
SHAPES.update(BLOT)
# The hold mark (audit P1-8): a thin ring with a heavy arc, the part of the hold a press must last;
# two arcs for the longer 1.5 s hold.
SHAPES["hold"] = union(ring(12, 12, 9, 1.6), arc(12, 12, 8.6, 5, 0, 135))
SHAPES["hold_long"] = union(ring(12, 12, 9, 1.6), arc(12, 12, 8.6, 5, 0, 110), arc(12, 12, 8.6, 5, 180, 290))

# Home (docs/agentlink/overhaul/HOME.md): the dock's marks, the Bluetooth switch off, the Legend's row.
SHAPES["library"] = union(
    rect_stroke(3, 4.5, 4.6, 15, 2),
    rect_stroke(9.6, 7, 4.6, 12.5, 2),
    poly([(16.4, 8.2), (19.6, 7.2), (22.2, 18.6), (19, 19.6), (16.4, 8.2)], 2),
    seg(1.5, 21.6, 22.5, 21.6, 2),
)
SHAPES["gear"] = union(
    ring(12, 12, 5.6, 2.8),
    *[rotate(seg(12, 2.6, 12, 5.4, 3.4), a) for a in range(0, 360, 45)],
)
SHAPES["transfer"] = union(
    seg(7.5, 20, 7.5, 5, 2.4),
    poly([(3.5, 9), (7.5, 5), (11.5, 9)], 2.4),
    seg(16.5, 4, 16.5, 19, 2.4),
    poly([(12.5, 15), (16.5, 19), (20.5, 15)], 2.4),
)
SHAPES["puzzle"] = union(
    minus(rect_stroke(3.5, 9, 13, 11.5, 2.2), disc(10, 9, 2.4), disc(16.5, 14.75, 2.4)),
    disc(10, 6.8, 2.9),
    disc(18.6, 14.75, 2.9),
)
BT = SHAPES["bt"]
SHAPES["bt_off"] = union(minus(BT, seg(3.5, 3.5, 20.5, 20.5, 5.5)), seg(3.5, 3.5, 20.5, 20.5, 2.2))
SHAPES["home"] = union(
    poly([(2.5, 11.5), (12, 3), (21.5, 11.5)], 2.4),
    poly([(5.5, 10.5), (5.5, 20.5), (18.5, 20.5), (18.5, 10.5)], 2.2),
    rect_stroke(10, 14.5, 4, 6, 2),
)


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

# Folio's sizes (PLAN.md 6.4). The Legend shows every glyph at 36 px.
STATES = ["wait", "question", "work", "done", "error", "idle"]
KINDS = ["other", "read", "edit", "run", "search", "web", "agent", "question", "plan", "git", "tests", "mcp"]
QUIET = ["monitor", "eye", "keyboard", "stop", "bell", "bell_on", "snooze", "rerun", "queue", "send"]
RAIL = ["back", "plug", "bt", "monitor_off", "pin", "pin_on", "legend", "spark", "bot", "run", "trail"]
SMALL = ["git", "pr", "files", "clock", "hourglass", "rerun", "warn", "folder", "spark", "bot", "bubble", "diff"]
SMALL += ["eye", "tests", "plan", "accept", "bolt"]
FOLIO = (
    [(n, px) for n in STATES for px in (52, 44, 36, 28)]
    + [(n, px) for n in KINDS for px in (36, 28, 20)]
    + [("check", 44), ("check", 20), ("cross", 44), ("cross", 20), ("always", 36)]
    + [(n, 36) for n in QUIET]
    + [(n, 28) for n in RAIL]
    + [(n, 20) for n in SMALL]
    + [("next", 28), ("diff", 28)]  # next: the banner; diff: Review's rail
    + [("glow", 28)]  # the Legend's settings row
    + [(n, 96) for n in ("blot_sleep", "blot_happy", "blot_busy", "blot_alert", "blot_sad")]  # FUN.md
    + [("blot_happy", 28), ("dial", 28)]  # the Legend's row for Blot and the Colophon
    + [(n, 36) for n in RAIL + SMALL + ["check", "cross", "always", "folder"]]
    + [("hold", 20), ("hold_long", 20), ("hold", 36), ("hold_long", 36)]  # the hold mark (audit P1-8)
    + [("monitor", 20), ("plug", 20)]  # a refusal "on the PC", a locked rule; the dock without usage
    + [(n, 36) for n in ("library", "gear", "transfer", "puzzle")]  # Home's dock (HOME.md)
    + [("bt_off", 28), ("home", 28), ("read", 96)]  # Bluetooth off; the Legend's Home row; no book yet
    + [("spark", 32)]  # the classic Home's Agents line, at its menu's icon size
)
# Sizes no screen draws (the wrap-up of PLAN 12 S8): left out of the header.
DROPPED = [("bubble", 20), ("pin_on", 36)]
GLYPHS += [g for i, g in enumerate(FOLIO) if g not in GLYPHS and g not in FOLIO[:i] and g not in DROPPED]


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


HEADER = "lib/AgentUi/include/AgentUi/Glyphs.h"


def render():
    out = [
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "// Generated by scripts/gen_agent_glyphs.py. Do not edit.",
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
        data = pack(raster(SHAPES[name], px), px)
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
