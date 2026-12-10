#!/usr/bin/env python3
"""Paints agentui_preview's scenes as 480 x 800 one-bit PNG pictures (PLAN 9.3).

    build/aui/agentui_preview build/aui/preview
    python3 lib/AgentUi/tools/preview.py [build/aui/preview] [docs/agentlink/overhaul/preview]

It also writes calm.tsv beside the pictures: one line a scene with its text runs, glyphs and frames
and its ink in percent of the picture (REFINE.md 2, C10: at most 10). CalmTest checks the other rules.
For the book pages it prints what the running head adds over the page alone (pulse-page; REFINE.md
7.4 asks under 0.5).

Each JSON file holds the drawing calls of one scene. Text is drawn with the repo's own TTFs at the
size the firmware rasterises them (points x 150 / 72 px), on the baseline the firmware's ascent
puts it; glyphs are the firmware's own masks. Close to the panel, not identical: the reader's
rasteriser measures and hints its letters on its own.
"""

import glob
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
SRC = os.path.join(ROOT, "lib", "EpdFont", "builtinFonts", "source")
FONTS = {
    # role: (file, points, ascent)
    "Title": ("NotoSans/NotoSans-Bold.ttf", 16, 36),
    "Body": ("NotoSans/NotoSans-Regular.ttf", 14, 32),
    "BodyBold": ("NotoSans/NotoSans-Bold.ttf", 14, 32),
    "Label": ("Ubuntu/UbuntuSans-SemiBold.ttf", 12, 24),
    "LabelBold": ("Ubuntu/UbuntuSans-ExtraBold.ttf", 12, 24),
    "Code": ("Ubuntu/UbuntuSans-SemiBold.ttf", 10, 20),
    "CodeBold": ("Ubuntu/UbuntuSans-ExtraBold.ttf", 10, 20),
    "Tiny": ("Ubuntu/UbuntuSans-SemiBold.ttf", 8, 16),
}
_cache = {}


def font(role):
    if role not in _cache:
        path, points, ascent = FONTS[role]
        _cache[role] = (ImageFont.truetype(os.path.join(SRC, path), round(points * 150 / 72)), ascent)
    return _cache[role]


def colour(op):
    return 0 if op.get("ink", 1) else 1


def paint(scene):
    img = Image.new("1", (scene["w"], scene["h"]), 1)
    d = ImageDraw.Draw(img)
    px = img.load()
    for op in scene["ops"]:
        kind = op["op"]
        x, y, w, h = op["x"], op["y"], op["w"], op["h"]
        c = colour(op)
        if w <= 0 or h <= 0:
            continue
        if kind == "fill":
            d.rectangle([x, y, x + w - 1, y + h - 1], fill=c)
        elif kind == "frame":
            d.rectangle([x, y, x + w - 1, y + h - 1], outline=c, width=op["weight"])
        elif kind == "roundFill":
            d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=op["radius"], fill=c)
        elif kind == "roundFrame":
            d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=op["radius"], outline=c, width=op["weight"])
        elif kind == "line":
            d.line([op["x1"], op["y1"], op["x2"], op["y2"]], fill=c, width=op["weight"])
        elif kind == "hatch":
            # As the firmware draws it: one-pixel 45 degree lines every `pitch` px.
            pitch = op["pitch"]
            for yy in range(y, y + h):
                start = x + ((pitch - ((yy - y) % pitch)) % pitch)
                for xx in range(start, x + w, pitch):
                    if 0 <= xx < scene["w"] and 0 <= yy < scene["h"]:
                        px[xx, yy] = 0
        elif kind == "glyph":
            size = op["size"]
            bits = bytes.fromhex(op["bits"])
            row_bytes = (size + 7) // 8
            for r in range(size):
                for col in range(size):
                    if (bits[r * row_bytes + (col >> 3)] >> (7 - (col & 7))) & 1 == 0:
                        xx, yy = x + col, y + r
                        if 0 <= xx < scene["w"] and 0 <= yy < scene["h"]:
                            px[xx, yy] = c
        elif kind == "text":
            f, ascent = font(op["font"])
            d.text((x, y + ascent), op["text"], font=f, fill=c, anchor="ls")
    return img


def calm_row(name, scene, img):
    ops = scene["ops"]
    texts = sum(1 for op in ops if op["op"] == "text")
    glyphs = sum(1 for op in ops if op["op"] == "glyph")
    frames = sum(1 for op in ops if op["op"] in ("frame", "roundFrame"))
    black = img.histogram()[0]
    ink = 100.0 * black / (img.width * img.height)
    return f"{name}\t{texts}\t{glyphs}\t{frames}\t{ink:.2f}", ink


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "aui", "preview")
    dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "docs", "agentlink", "overhaul", "preview")
    os.makedirs(dst, exist_ok=True)
    files = sorted(glob.glob(os.path.join(src, "*.json")))
    if not files:
        sys.exit(f"no scenes in {src}: run build/aui/agentui_preview {src} first")
    rows = ["scene\ttexts\tglyphs\tframes\tink_percent"]
    inks = {}
    for path in files:
        with open(path, encoding="utf-8") as f:
            scene = json.load(f)
        name = os.path.splitext(os.path.basename(path))[0]
        out = os.path.join(dst, name + ".png")
        img = paint(scene)
        img.save(out, optimize=True)
        row, ink = calm_row(name, scene, img)
        rows.append(row)
        inks[name] = ink
        print(out + (f"  (ink {ink:.1f}%, over 10%)" if ink > 10 else ""))
    if "pulse-page" in inks:
        for name in sorted(n for n in inks if n.startswith("pulse-") and n not in ("pulse-page", "pulse-overlay")):
            more = inks[name] - inks["pulse-page"]
            print(f"{name}: the head adds {more:.2f}% ink" + ("  (over 0.5)" if more >= 0.5 else ""))
    with open(os.path.join(dst, "calm.tsv"), "w", encoding="utf-8") as f:
        f.write("\n".join(rows) + "\n")


if __name__ == "__main__":
    main()
