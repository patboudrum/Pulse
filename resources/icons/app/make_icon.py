#!/usr/bin/env python3
"""Draws pulse.png, the application icon (tray icon now, window / package icon later).

    python3 resources/icons/app/make_icon.py

A rounded square in the default skin's accent colours with a white "pulse" line. Drawn at 8x and
reduced, so the edges are smooth. 128 px: the notification area shows it at 16-32 px (Qt scales it
down), a launcher at up to 128. Written for PULSE; GPL-3.0-or-later like the rest.
"""
from PIL import Image, ImageDraw
import os

SIZE, SCALE = 128, 8
N = SIZE * SCALE


def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


# Diagonal gradient, top-left to bottom-right.
TOP, BOTTOM = (124, 92, 255), (56, 189, 248)
bg = Image.new("RGB", (N, N))
px = bg.load()
for y in range(N):
    for x in range(N):
        px[x, y] = lerp(TOP, BOTTOM, (x + y) / (2 * (N - 1)))

mask = Image.new("L", (N, N), 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, N - 1, N - 1), radius=int(N * 0.22), fill=255)
icon = bg.convert("RGBA")
icon.putalpha(mask)

# The pulse: flat, a spike up, a deeper spike down, flat.
d = ImageDraw.Draw(icon)
pts = [(0.14, 0.52), (0.34, 0.52), (0.43, 0.24), (0.55, 0.80), (0.64, 0.52), (0.86, 0.52)]
pts = [(x * N, y * N) for x, y in pts]
w = int(N * 0.075)
d.line(pts, fill=(255, 255, 255, 255), width=w, joint="curve")
for x, y in (pts[0], pts[-1]):  # round caps
    d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=(255, 255, 255, 255))

out = icon.resize((SIZE, SIZE), Image.LANCZOS)
out.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), "pulse.png"), optimize=True)
