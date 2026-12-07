#!/usr/bin/env python3
"""Generate demo covers for the top-screen prototype (no third-party images)."""

import math

from PIL import Image, ImageDraw, ImageFilter

W = H = 600


def gradient(top, bottom):
    img = Image.new("RGB", (1, H))
    px = img.load()
    for y in range(H):
        t = y / (H - 1)
        px[0, y] = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3))
    return img.resize((W, H))


def cover_a():
    img = gradient((0x1B, 0x2E, 0x4A), (0x07, 0x0B, 0x13)).convert("RGBA")
    cx, cy, r = W * 0.60, H * 0.42, W * 0.115
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse([cx - r * 1.8, cy - r * 1.8, cx + r * 1.8, cy + r * 1.8],
               fill=(0xF2, 0xA8, 0x6B, 130))
    img = Image.alpha_composite(img, glow.filter(ImageFilter.GaussianBlur(34)))
    d = ImageDraw.Draw(img, "RGBA")
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(0xFF, 0xC2, 0x8A, 235))
    d.ellipse([cx - r * 0.62, cy - r * 0.62, cx + r * 0.62, cy + r * 0.62],
              fill=(0xFF, 0xE0, 0xBE, 245))
    # hills, back then front
    d.polygon([(0, H * 0.72), (W * 0.24, H * 0.56), (W * 0.48, H * 0.74),
               (W * 0.70, H * 0.60), (W, H * 0.75), (W, H), (0, H)],
              fill=(0x12, 0x1A, 0x26, 245))
    d.polygon([(0, H * 0.82), (W * 0.30, H * 0.70), (W * 0.58, H * 0.84),
               (W * 0.82, H * 0.72), (W, H * 0.82), (W, H), (0, H)],
              fill=(0x08, 0x0C, 0x12, 255))
    # water reflection
    for i in range(8):
        y = H * (0.86 + i * 0.016)
        half = W * (0.24 - i * 0.022)
        d.line([(cx - half, y), (cx + half, y)],
               fill=(0xE8, 0x9B, 0x62, max(18, 80 - i * 9)), width=2)
    return img


def cover_b():
    img = gradient((0x0B, 0x2E, 0x33), (0x04, 0x0B, 0x10)).convert("RGBA")
    cx, cy, r = W * 0.68, H * 0.26, W * 0.095
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(glow).ellipse([cx - r * 2.0, cy - r * 2.0, cx + r * 2.0, cy + r * 2.0],
                                 fill=(0xD8, 0xF2, 0xE2, 90))
    img = Image.alpha_composite(img, glow.filter(ImageFilter.GaussianBlur(30)))
    d = ImageDraw.Draw(img, "RGBA")
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(0xEA, 0xF4, 0xEC, 235))
    # stars
    stars = [(0.12, 0.12), (0.28, 0.22), (0.44, 0.10), (0.82, 0.14), (0.90, 0.30),
             (0.20, 0.38), (0.55, 0.30), (0.35, 0.07)]
    for i, (sx, sy) in enumerate(stars):
        rr = 1.5 + (i % 3)
        d.ellipse([W * sx - rr, H * sy - rr, W * sx + rr, H * sy + rr],
                  fill=(0xE6, 0xF0, 0xEA, 150 + (i % 4) * 20))
    # sea
    d.rectangle([0, H * 0.52, W, H], fill=(0x05, 0x14, 0x19, 235))
    for i in range(10):
        y0 = H * (0.56 + i * 0.043)
        amp = 7 + i * 1.5
        pts = [(x, y0 + amp * math.sin(x / W * math.pi * 2 * 1.6 + i * 0.9))
               for x in range(0, W + 8, 8)]
        d.line(pts, fill=(0x31, 0xC2, 0x7C, max(22, 95 - i * 8)), width=3)
    # moon glitter on the water
    for i in range(7):
        y = H * (0.58 + i * 0.05)
        half = W * (0.05 + i * 0.008)
        d.line([(cx - half, y), (cx + half, y)],
               fill=(0xD8, 0xF2, 0xE2, max(16, 70 - i * 8)), width=2)
    return img


for name, maker in (("cover-a.png", cover_a), ("cover-b.png", cover_b)):
    maker().convert("RGB").save(name, quality=92)
print("covers written")
