#!/usr/bin/env python3
"""Draws the Agents screens' glyphs as 1 bpp masks (bit 0 = ink, MSB first, rows padded to bytes).

    python3 scripts/gen_agent_glyphs.py > src/activities/agentlink/AgentGlyphs.h

Plain geometry on a 24-unit grid, rasterised at each size a screen uses. A mask has one colour:
the screen picks black or white when it draws it (agentscreens::drawGlyph), so the same "needs
you" disc is white on the black banner and black elsewhere. The shapes match the design canvas.
"""

import math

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


def union(*fs):
    return lambda x, y: any(f(x, y) for f in fs)


def minus(a, *bs):
    return lambda x, y: a(x, y) and not any(b(x, y) for b in bs)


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
}

# (shape, size in px): only the sizes the screens draw.
GLYPHS = [
    ("wait", 32),  # banners: request, done, error
    ("done", 32),
    ("error", 32),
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
    ("edit", 48),  # session steps
    ("run", 48),
    ("read", 48),
    ("search", 48),
    ("web", 48),
    ("other", 48),
    ("edit", 36),  # session steps beside the last message (72 px tiles)
    ("run", 36),
    ("read", 36),
    ("search", 36),
    ("web", 36),
    ("other", 36),
    ("run", 34),  # request kind
    ("question", 34),
    ("check", 36),  # answers
    ("cross", 36),
    ("always", 28),
    ("monitor", 28),
    ("monitor", 34),
    ("monitor_off", 28),
    ("monitor_ok", 120),
    ("monitor_off_thin", 120),
    ("back", 28),
    ("next", 24),
    ("spark", 28),
    ("bt", 28),  # pairing
    ("bt", 96),
    ("bubble", 28),  # the message reader's header
    ("bubble", 30),  # the message card
    ("keyboard", 28),  # the keyboard's header
    ("keyboard", 44),  # the keyboard button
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


def main():
    print("#pragma once")
    print()
    print("#include <cstdint>")
    print()
    print("// Generated by scripts/gen_agent_glyphs.py. Do not edit.")
    print("namespace agentglyph {")
    print()
    print("struct Glyph {")
    print("  uint8_t size;         // square, px")
    print("  const uint8_t* bits;  // bit 0 = ink, MSB first, rows padded to bytes")
    print("};")
    print()
    for name, px in GLYPHS:
        data = pack(raster(SHAPES[name], px), px)
        ident = f"{name}{px}"
        print(f"static const uint8_t {ident}_bits[] = {{")
        for i in range(0, len(data), 18):
            print("    " + ", ".join(f"0x{b:02X}" for b in data[i : i + 18]) + ",")
        print("};")
        print(f"static constexpr Glyph {ident} = {{{px}, {ident}_bits}};")
    print()
    print("}  // namespace agentglyph")


if __name__ == "__main__":
    main()
