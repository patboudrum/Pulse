#!/usr/bin/env python3
"""Draws the application icon in every form the packages need.

    python3 resources/icons/app/make_icon.py

Writes next to this script:
  pulse.png               128 px: the notification-area icon (embedded in the program) and the 128 px icon of packages
  pulse-16/32/48/64/256/512.png   the other sizes of the Linux icon theme (hicolor)
  pulse.svg               the same drawing, scalable (AppStream, Flatpak, desktops that prefer it)
  pulse.ico               16-256 px, for pulse.exe, the installer and the shortcuts (Windows)

A rounded square in the default skin's accent colours with a white "pulse" line. Each size is drawn
at 8x and reduced, so the edges are smooth; below 64 px the line is thicker so it stays readable.
Written for PULSE; GPL-3.0-or-later like the rest.
"""
from PIL import Image, ImageDraw
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SUPERSAMPLE = 8
TOP, BOTTOM = (124, 92, 255), (56, 189, 248)  # diagonal gradient, top-left to bottom-right
# The pulse: flat, a spike up, a deeper spike down, flat (fractions of the icon's side).
POINTS = [(0.14, 0.52), (0.34, 0.52), (0.43, 0.24), (0.55, 0.80), (0.64, 0.52), (0.86, 0.52)]
RADIUS = 0.22  # corner radius, fraction of the side


def line_width(size):
    return 0.115 if size <= 32 else 0.09 if size <= 64 else 0.075


def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def gradient(n):
    img = Image.new("RGB", (n, n))
    px = img.load()
    for y in range(n):
        for x in range(n):
            px[x, y] = lerp(TOP, BOTTOM, (x + y) / (2 * (n - 1)))
    return img


def draw(size):
    n = size * SUPERSAMPLE
    # The gradient is smooth: computing it at the final size and stretching it is exact enough.
    bg = gradient(size).resize((n, n), Image.BILINEAR)
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, n - 1, n - 1), radius=int(n * RADIUS), fill=255)
    icon = bg.convert("RGBA")
    icon.putalpha(mask)
    d = ImageDraw.Draw(icon)
    pts = [(x * n, y * n) for x, y in POINTS]
    w = int(n * line_width(size))
    white = (255, 255, 255, 255)
    d.line(pts, fill=white, width=w, joint="curve")
    for x, y in (pts[0], pts[-1]):  # round caps
        d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=white)
    return icon.resize((size, size), Image.LANCZOS)


def svg():
    s = 128
    pts = " ".join(f"{x * s:g},{y * s:g}" for x, y in POINTS)
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" width="{s}" height="{s}" viewBox="0 0 {s} {s}">
  <defs>
    <linearGradient id="g" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="#{TOP[0]:02x}{TOP[1]:02x}{TOP[2]:02x}"/>
      <stop offset="1" stop-color="#{BOTTOM[0]:02x}{BOTTOM[1]:02x}{BOTTOM[2]:02x}"/>
    </linearGradient>
  </defs>
  <rect width="{s}" height="{s}" rx="{RADIUS * s:g}" fill="url(#g)"/>
  <polyline points="{pts}" fill="none" stroke="#ffffff" stroke-width="{line_width(s) * s:g}" stroke-linecap="round" stroke-linejoin="round"/>
</svg>
"""


for size in (16, 32, 48, 64, 128, 256, 512):
    name = "pulse.png" if size == 128 else f"pulse-{size}.png"
    draw(size).save(os.path.join(HERE, name), optimize=True)

with open(os.path.join(HERE, "pulse.svg"), "w", encoding="utf-8") as f:
    f.write(svg())

# Windows picks the entry nearest to what it needs: every size is drawn on purpose (not scaled from one).
ico_sizes = (16, 24, 32, 48, 64, 128, 256)
frames = [draw(s) for s in ico_sizes]
frames[-1].save(os.path.join(HERE, "pulse.ico"), format="ICO", sizes=[(s, s) for s in ico_sizes],
                append_images=frames[:-1])
