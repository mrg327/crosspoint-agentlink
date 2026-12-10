#!/usr/bin/env python3
"""Line icons as one-bit masks with a stroke measured in panel pixels (REFINE.md 4).

The reader's own icons are Lucide drawings: a 24-unit grid, a 2-unit line, round ends and round
joins. A drawing scaled up takes its line with it, so a glyph at 32 px is heavier than one at 24 px.
This module reads the same drawings and strokes them at a width given in pixels, so every size of
a glyph has the same line.

    polys = svg_polylines("lib/AgentUi/tools/lucide/bell.svg")
    rows = stroke_rows(polys, 24, 2)        # rows[y][x] is True where there is ink

It reads the part of SVG that Lucide uses: path (M L H V C S Q T A Z, absolute and relative),
circle, ellipse, rect (with rx), line, polyline and polygon.
"""

import math
import re

from PIL import Image, ImageDraw

GRID = 24.0  # the drawings' units
SS = 8  # supersampling per axis
NUMBER = re.compile(r"[-+]?(?:\d*\.\d+|\d+\.?)(?:[eE][-+]?\d+)?")
TOKEN = re.compile(r"([MmLlHhVvCcSsQqTtAaZz])|(" + NUMBER.pattern + ")")
ARC_STEPS = 24
CURVE_STEPS = 16


def _arc(x1, y1, rx, ry, turn, large, sweep, x2, y2):
    """The points of an SVG elliptical arc after its start (the centre form of the SVG spec, F.6.5)."""
    if rx == 0 or ry == 0:
        return [(x2, y2)]
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    dx, dy = (x1 - x2) / 2, (y1 - y2) / 2
    px, py = c * dx + s * dy, -s * dx + c * dy
    rx, ry = abs(rx), abs(ry)
    scale = px * px / (rx * rx) + py * py / (ry * ry)
    if scale > 1:
        rx, ry = rx * math.sqrt(scale), ry * math.sqrt(scale)
    num = rx * rx * ry * ry - rx * rx * py * py - ry * ry * px * px
    den = rx * rx * py * py + ry * ry * px * px
    k = math.sqrt(max(0.0, num / den)) if den else 0.0
    if large == sweep:
        k = -k
    cxp, cyp = k * rx * py / ry, -k * ry * px / rx
    cx, cy = c * cxp - s * cyp + (x1 + x2) / 2, s * cxp + c * cyp + (y1 + y2) / 2

    def angle(ux, uy, vx, vy):
        return math.atan2(ux * vy - uy * vx, ux * vx + uy * vy)

    start = angle(1, 0, (px - cxp) / rx, (py - cyp) / ry)
    span = angle((px - cxp) / rx, (py - cyp) / ry, (-px - cxp) / rx, (-py - cyp) / ry)
    if not sweep and span > 0:
        span -= 2 * math.pi
    if sweep and span < 0:
        span += 2 * math.pi
    out = []
    for i in range(1, ARC_STEPS + 1):
        t = start + span * i / ARC_STEPS
        ex, ey = rx * math.cos(t), ry * math.sin(t)
        out.append((c * ex - s * ey + cx, s * ex + c * ey + cy))
    return out


def _split_arc_flags(d):
    """SVG lets an arc's two flags run into the next number ("a2 2 0 01-2 2"): put spaces back."""
    out, pos = [], 0
    for m in re.finditer(r"[Aa]([^A-Za-z]*)", d):
        out.append(d[pos : m.start(1)])
        args, parts, count, i = m.group(1), [], 0, 0
        while i < len(args):
            num = NUMBER.match(args, i)
            if not num:
                parts.append(args[i])
                i += 1
                continue
            if count % 7 in (3, 4) and len(num.group(0)) > 1 and num.group(0)[0] in "01":
                parts.append(num.group(0)[0] + " ")  # a flag is one digit
                i += 1
            else:
                parts.append(num.group(0) + " ")
                i = num.end()
            count += 1
        out.append("".join(parts))
        pos = m.end(1)
    out.append(d[pos:])
    return "".join(out)


def path_polylines(d):
    """An SVG path's `d` as a list of polylines; a closed subpath repeats its first point."""
    tokens = [(m.group(1), m.group(2)) for m in TOKEN.finditer(_split_arc_flags(d))]
    polys, cur = [], []
    x = y = start_x = start_y = 0.0
    cmd, last_cubic, last_quad = None, None, None
    i = 0

    def take(n):
        nonlocal i
        values = [float(tokens[i + j][1]) for j in range(n)]
        i += n
        return values

    while i < len(tokens):
        if tokens[i][0]:
            cmd = tokens[i][0]
            i += 1
            if cmd in "Zz":
                if cur:
                    cur.append((start_x, start_y))
                    polys.append(cur)
                    cur = []
                x, y = start_x, start_y
                continue
        rel = cmd.islower()
        ox, oy = (x, y) if rel else (0.0, 0.0)
        op = cmd.upper()
        if not cur and op != "M":
            cur = [(x, y)]
        if op == "M":
            nx, ny = take(2)
            nx, ny = nx + ox, ny + oy
            if cur:
                polys.append(cur)
            cur = [(nx, ny)]
            x, y, start_x, start_y = nx, ny, nx, ny
            cmd = "l" if rel else "L"  # further pairs are line-tos
            last_cubic = last_quad = None
        elif op == "L":
            nx, ny = take(2)
            x, y = nx + ox, ny + oy
            cur.append((x, y))
            last_cubic = last_quad = None
        elif op == "H":
            x = take(1)[0] + ox
            cur.append((x, y))
            last_cubic = last_quad = None
        elif op == "V":
            y = take(1)[0] + oy
            cur.append((x, y))
            last_cubic = last_quad = None
        elif op in "CS":
            if op == "C":
                x1, y1, x2, y2, nx, ny = take(6)
                x1, y1 = x1 + ox, y1 + oy
            else:
                x2, y2, nx, ny = take(4)
                x1, y1 = (2 * x - last_cubic[0], 2 * y - last_cubic[1]) if last_cubic else (x, y)
            x2, y2, nx, ny = x2 + ox, y2 + oy, nx + ox, ny + oy
            for k in range(1, CURVE_STEPS + 1):
                t = k / CURVE_STEPS
                u = 1 - t
                cur.append(
                    (
                        u**3 * x + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t**3 * nx,
                        u**3 * y + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t**3 * ny,
                    )
                )
            last_cubic, last_quad = (x2, y2), None
            x, y = nx, ny
        elif op in "QT":
            if op == "Q":
                x1, y1, nx, ny = take(4)
                x1, y1 = x1 + ox, y1 + oy
            else:
                nx, ny = take(2)
                x1, y1 = (2 * x - last_quad[0], 2 * y - last_quad[1]) if last_quad else (x, y)
            nx, ny = nx + ox, ny + oy
            for k in range(1, CURVE_STEPS + 1):
                t = k / CURVE_STEPS
                u = 1 - t
                cur.append((u * u * x + 2 * u * t * x1 + t * t * nx, u * u * y + 2 * u * t * y1 + t * t * ny))
            last_quad, last_cubic = (x1, y1), None
            x, y = nx, ny
        elif op == "A":
            rx, ry, turn, large, sweep, nx, ny = take(7)
            nx, ny = nx + ox, ny + oy
            cur.extend(_arc(x, y, rx, ry, turn, int(large), int(sweep), nx, ny))
            x, y = nx, ny
            last_cubic = last_quad = None
        else:
            raise ValueError(f"path command {cmd!r} is not supported")
    if cur:
        polys.append(cur)
    return polys


def circle(cx, cy, r, steps=48):
    """A closed polyline around a circle, for hand-drawn glyphs."""
    return [
        (cx + r * math.cos(2 * math.pi * k / steps), cy + r * math.sin(2 * math.pi * k / steps))
        for k in range(steps + 1)
    ]


def svg_polylines(path):
    """Every shape of an SVG file as polylines in the drawing's units."""
    with open(path, encoding="utf-8") as f:
        src = f.read()
    polys = []
    for m in re.finditer(r"<(path|circle|ellipse|rect|line|polyline|polygon)\b([^>]*?)/?>", src):
        tag, attrs = m.group(1), dict(re.findall(r'([\w:-]+)="([^"]*)"', m.group(2)))

        def num(key, default=0.0):
            return float(attrs.get(key, default))

        if tag == "path":
            polys += path_polylines(attrs["d"])
        elif tag == "circle":
            polys.append(circle(num("cx"), num("cy"), num("r")))
        elif tag == "ellipse":
            ring = circle(0, 0, 1)
            polys.append([(num("cx") + num("rx") * px, num("cy") + num("ry") * py) for px, py in ring])
        elif tag == "rect":
            x, y, w, h, r = num("x"), num("y"), num("width"), num("height"), num("rx", num("ry"))
            if r <= 0:
                polys.append([(x, y), (x + w, y), (x + w, y + h), (x, y + h), (x, y)])
            else:
                polys += path_polylines(
                    f"M{x + r} {y}h{w - 2 * r}a{r} {r} 0 0 1 {r} {r}v{h - 2 * r}a{r} {r} 0 0 1 {-r} {r}"
                    f"h{-(w - 2 * r)}a{r} {r} 0 0 1 {-r} {-r}v{-(h - 2 * r)}a{r} {r} 0 0 1 {r} {-r}z"
                )
        elif tag == "line":
            polys.append([(num("x1"), num("y1")), (num("x2"), num("y2"))])
        else:
            values = [float(v) for v in NUMBER.findall(attrs["points"])]
            points = list(zip(values[0::2], values[1::2]))
            if tag == "polygon":
                points.append(points[0])
            polys.append(points)
    return polys


def _stroke(draw, poly, k, width, ink, cap):
    points = [(x * k, y * k) for x, y in poly]
    if len(points) > 1:
        draw.line(points, fill=ink, width=max(1, round(width)), joint="curve")
    if cap == "round":
        for x, y in points:
            draw.ellipse([x - width / 2, y - width / 2, x + width / 2, y + width / 2], fill=ink)


def stroke_rows(polys, px, stroke_px, fills=(), knockouts=(), cap="round"):
    """Polylines in drawing units as px rows of booleans (True = ink).

    stroke_px is the line's width in pixels at this size. `fills` are closed polylines painted
    solid before the strokes. `knockouts` are (polylines, width in px, fills) taken back out of the
    ink afterwards: the paper showing through a solid shape. cap is "round" or "butt".
    """
    k = px / GRID * SS
    image = Image.new("L", (px * SS, px * SS), 0)
    draw = ImageDraw.Draw(image)
    for poly in fills:
        draw.polygon([(x * k, y * k) for x, y in poly], fill=255)
    for poly in polys:
        _stroke(draw, poly, k, stroke_px * SS, 255, cap)
    for holes, width_px, hole_fills in knockouts:
        for poly in hole_fills:
            draw.polygon([(x * k, y * k) for x, y in poly], fill=0)
        for poly in holes:
            _stroke(draw, poly, k, width_px * SS, 0, "round")
    small = image.resize((px, px), Image.BOX)
    data = small.load()
    return [[data[x, y] >= 128 for x in range(px)] for y in range(px)]
