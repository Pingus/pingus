#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

"""Draw the graphics of the "Artificial Pinguligence" levelset.

Run from the repository root, writes PNG and .sprite files below
data/images/. Needs Pillow and NumPy. The output is reproducible, all
random numbers come from fixed seeds.

Ground pieces are 32 pixel aligned and fully opaque up to their edge, so
that they can be put next to each other without gaps in the collision map.
"""

import math
import os
import random

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = "data/images"
SS = 4  # supersampling factor

MASK = (22, 88, 66)
MASK_DARK = (15, 64, 50)
TRACE = (52, 140, 98)
GOLD = (222, 180, 84)
GOLD_DARK = (140, 102, 40)
SILK = (214, 232, 220)
CYAN = (110, 235, 245)


def save(img, name):
    path = os.path.join(ROOT, name + ".png")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path, optimize=True)


def save_sprite(name, *lines):
    with open(os.path.join(ROOT, name + ".sprite"), "w", encoding="utf-8") as out:
        out.write("(pingus-sprite \n  " + "\n  ".join(lines) + ")\n")


def font(size):
    return ImageFont.load_default(size)


def canvas(w, h, color=(0, 0, 0, 0)):
    img = Image.new("RGBA", (w * SS, h * SS), color)
    return img, ImageDraw.Draw(img)


def shrink(img):
    # Premultiply, so that transparent pixels do not darken the edges
    return img.convert("RGBa").resize((img.width // SS, img.height // SS), Image.LANCZOS).convert("RGBA")


def opaque(img):
    img.putalpha(255)
    return img


def s(*values):
    return [v * SS for v in values]


def text(draw, xy, string, size, color, anchor="mm"):
    draw.text((xy[0] * SS, xy[1] * SS), string, font=font(size * SS), fill=color, anchor=anchor)


def noise(img, amount, seed):
    rng = np.random.default_rng(seed)
    a = np.asarray(img).astype(np.int16)
    a[..., :3] += rng.integers(-amount, amount + 1, a.shape[:2])[..., None]
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGBA")


# Circuit boards


def pcb(w, h, seed, top=True, label=None):
    rng = random.Random(seed)
    img, d = canvas(w, h, MASK + (255,))

    # Copper fill below the solder mask
    for _ in range(w * h // 5000 + 1):
        x, y = rng.randrange(0, w, 8), rng.randrange(8, h, 8)
        d.rectangle(s(x, y, x + rng.choice((16, 24, 40)), y + rng.choice((8, 16))), fill=MASK_DARK)

    # Buses of parallel traces with the usual 45 degree bends
    for _ in range(max(2, w * h // 2600)):
        x, y = rng.randrange(-16, w, 8) + 4, rng.randrange(12, h, 8) + 4
        n, run, step = rng.choice((1, 2, 3)), rng.randrange(16, 72, 8), rng.choice((-16, -8, 8, 16))
        for i in range(n):
            pts = [(x, y + i * 5), (x + run, y + i * 5),
                   (x + run + abs(step), y + i * 5 + step), (x + 2 * run, y + i * 5 + step)]
            d.line([(px * SS, py * SS) for px, py in pts], fill=TRACE, width=2 * SS, joint="curve")
        for px, py in ((x, y), (x + 2 * run, y + step)):
            d.ellipse(s(px - 3.5, py - 3.5, px + 3.5, py + 3.5), fill=GOLD)
            d.ellipse(s(px - 1.5, py - 1.5, px + 1.5, py + 1.5), fill=(24, 34, 30))

    # Small parts: resistors and capacitors
    for _ in range(w * h // 4200):
        x, y = rng.randrange(6, max(7, w - 18)), rng.randrange(16, max(17, h - 10))
        body = rng.choice(((38, 38, 44), (170, 130, 84), (58, 74, 120)))
        d.rectangle(s(x, y, x + 13, y + 6), fill=(206, 210, 212))
        d.rectangle(s(x + 3, y - 0.5, x + 10, y + 6.5), fill=body)

    if label:
        text(d, (w / 2, h / 2 + 4), label, 12, SILK)

    if top:
        # Gold edge connector to walk on
        d.rectangle(s(0, 0, w, 8), fill=GOLD_DARK)
        for x in range(0, w, 8):
            d.rectangle(s(x + 1, 0, x + 6.5, 7), fill=GOLD)
            d.rectangle(s(x + 1, 0, x + 6.5, 1.6), fill=(255, 236, 170))
        d.rectangle(s(0, 8, w, 9.5), fill=(10, 44, 36))
    return noise(opaque(shrink(img)), 4, seed)


def pcb_slope(w, h, seed):
    """Rises to the right"""
    img = pcb(w, h, seed, top=False)
    d = ImageDraw.Draw(img)
    for x in range(w):
        y = h - 1 - x * h // w
        d.line((x, y, x, y + 6), fill=GOLD if x % 8 not in (0, 7) else GOLD_DARK)
        d.point((x, y), fill=(255, 236, 170))
        d.point((x, y + 7), fill=(10, 44, 36))
    a = np.asarray(img).copy()
    for x in range(w):
        a[:h - 1 - x * h // w, x, 3] = 0
    return Image.fromarray(a, "RGBA")


# Metal, neither diggers nor bombers get through


def chip(w, h, label, sub=""):
    img, d = canvas(w, h, (150, 156, 164, 255))
    for x in range(4, w - 4, 8):
        for y0, y1 in ((0, 7), (h - 7, h)):
            d.rectangle(s(x, y0, x + 4.5, y1), fill=(226, 230, 234))
        d.rectangle(s(x + 4.5, 0, x + 8, 7), fill=(84, 90, 98))
        d.rectangle(s(x + 4.5, h - 7, x + 8, h), fill=(84, 90, 98))
    d.rectangle(s(0, 6, w, h - 6), fill=(36, 38, 46))
    d.rectangle(s(0, 6, w, 8), fill=(86, 90, 102))
    d.rectangle(s(0, h - 8, w, h - 6), fill=(18, 19, 24))
    d.ellipse(s(5, h - 18, 11, h - 12), fill=(66, 70, 80))
    text(d, (w / 2, h / 2 - (4 if sub else 0)), label, 13, (200, 206, 214))
    if sub:
        text(d, (w / 2, h / 2 + 9), sub, 8, (142, 148, 160))
    return noise(opaque(shrink(img)), 3, w * h)


def heatsink(w, h):
    img, d = canvas(w, h, (118, 128, 142, 255))
    along = range(0, w, 8) if w >= h else range(0, h, 8)
    for i in along:
        a, b, c = (i, 0, i + 2), (i + 2, 0, i + 5), (i + 5, 0, i + 8)
        for (lo, _, hi), color in ((a, (218, 226, 236)), (b, (152, 164, 180)), (c, (70, 78, 92))):
            d.rectangle(s(lo, 0, hi, h) if w >= h else s(0, lo, w, hi), fill=color)
    if w >= h:
        d.rectangle(s(0, 0, w, 4), fill=(206, 214, 224))
        d.rectangle(s(0, h - 4, w, h), fill=(84, 92, 106))
    else:
        d.rectangle(s(0, 0, 4, h), fill=(206, 214, 224))
        d.rectangle(s(w - 4, 0, w, h), fill=(84, 92, 106))
    return noise(opaque(shrink(img)), 3, w + h)


# Tokens


def token(word, hue):
    f = font(17 * SS)
    width = int(math.ceil((f.getlength(word) / SS + 18) / 8) * 8)
    img, d = canvas(width, 32)
    base = Image.new("HSV", (1, 1), (hue, 120, 214)).convert("RGB").getpixel((0, 0))
    dark = tuple(c * 5 // 9 for c in base)
    light = tuple(min(255, c + 46) for c in base)
    d.rounded_rectangle(s(0, 0, width - 0.25, 31.75), 5 * SS, fill=dark)
    d.rounded_rectangle(s(0, 0, width - 0.25, 28), 5 * SS, fill=light)
    d.rounded_rectangle(s(1.5, 2, width - 1.75, 28), 4 * SS, fill=base)
    text(d, (width / 2, 15.5), word, 17, (30, 28, 44))
    return shrink(img)


# Paperclips


def clip_path(length, width):
    """Center line of a paperclip lying on its side"""
    def arc(cx, cy, r, a0, a1):
        return [(cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)))
                for a in np.linspace(a0, a1, 24)]
    r = width / 2
    pts = [(length * 0.30, width * 0.80)]
    pts += arc(length - r * 0.80, width * 0.46, r * 0.68, 90, -90)
    pts += arc(r * 0.95, width * 0.5 - r * 0.02, r * 0.86, -90, -270)
    pts += arc(length - r, width * 0.56, r * 0.76 + 2, 90, 0)[:1]
    pts += arc(length - r * 1.9, width * 0.64, r * 0.62, 90, -90)
    pts += [(length * 0.26, width * 0.33)]
    return pts


def draw_clip(img, cx, cy, length, width, angle, color, wire):
    ca, sa = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    pts = []
    for x, y in clip_path(length, width):
        x, y = x - length / 2, y - width / 2
        pts.append(((cx + x * ca - y * sa) * SS, (cy + x * sa + y * ca) * SS))
    d = ImageDraw.Draw(img)
    dark = tuple(c * 2 // 5 for c in color)
    light = tuple(min(255, c + 60) for c in color)
    for offset, col, w in ((0.9, dark, wire + 1.6), (0, color, wire), (-0.7, light, wire * 0.3)):
        p = [(x + offset * SS * 0.5, y + offset * SS * 0.8) for x, y in pts]
        d.line(p, fill=col + (255,), width=int(w * SS), joint="curve")
        for x, y in (p[0], p[-1]):
            r = w * SS / 2
            d.ellipse((x - r, y - r, x + r, y + r), fill=col + (255,))


CLIP_COLORS = ((196, 202, 212), (178, 186, 200), (214, 178, 92), (206, 104, 92), (104, 150, 208))


def paperclips(w, h, seed, heap):
    """A block of paperclips. Heaps have an uneven upper edge."""
    rng = random.Random(seed)
    img, d = canvas(w, h)

    def surface(x):
        if not heap:
            return 0
        t = x / w
        return h * (1 - math.sin(math.pi * t) ** 0.7) + 3 * math.sin(t * 19)

    d.polygon([(0, h * SS)] + [(x * SS, max(0, surface(x)) * SS) for x in range(w + 1)] + [(w * SS, h * SS)],
              fill=(62, 66, 80, 255))
    body = img.getchannel("A")
    for _ in range(w * h // 90):
        x, y = rng.uniform(0, w), rng.uniform(0, h)
        draw_clip(img, x, y, 36, 13, rng.uniform(0, 360), rng.choice(CLIP_COLORS), 2.1)
    img.putalpha(body)
    out = shrink(img)
    return out if heap else opaque(out)


def big_clip():
    img, _ = canvas(224, 88)
    draw_clip(img, 112, 43, 212, 78, 0, (198, 206, 218), 9)
    return shrink(img)


# Loss landscape


def loss_height(x):
    """Surface of the loss landscape used by "Gradient Descent", y down"""
    points = ((0, 96), (250, 96), (330, 128), (470, 268), (560, 300), (650, 300),
              (690, 270), (706, 150), (760, 126), (800, 140), (816, 270),
              (900, 384), (1040, 470), (1180, 480), (1290, 470), (1330, 420), (1350, 200),
              (1400, 96), (1536, 80))
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        if x0 <= x <= x1:
            t = (x - x0) / (x1 - x0)
            return y0 + (y1 - y0) * (1 - math.cos(math.pi * t)) / 2
    raise ValueError(x)


def landscape():
    w, h = 1536, 640
    ramp = np.array(((253, 226, 72), (150, 214, 82), (56, 174, 126), (34, 134, 142),
                     (52, 96, 142), (70, 58, 130), (62, 22, 92)), dtype=float)
    a = np.zeros((h, w, 4), dtype=np.uint8)
    for x in range(w):
        top = int(round(loss_height(x)))
        ys = np.arange(top, h)
        # Contours flatten out with depth
        level = np.clip((ys - 70 + 0.18 * (ys - top) * math.sin(x / 90)) / 500, 0, 0.999) * (len(ramp) - 1)
        i = level.astype(int)
        f = (level - i)[:, None]
        color = ramp[i] * (1 - f) + ramp[i + 1] * f
        color[(level * 4) % 1 < 0.09] *= 0.72
        a[top:, x, :3] = color
        a[top:, x, 3] = 255
        a[top:top + 5, x, :3] = (250, 250, 236)
        a[top + 5:top + 7, x, :3] = (52, 44, 70)
    return noise(Image.fromarray(a, "RGBA"), 3, 7)


# Decorations


def neuron(size):
    img, d = canvas(size, size)
    yy, xx = np.mgrid[0:size * SS, 0:size * SS] / SS
    r = size / 2 - 0.5
    dist = np.hypot(xx - size / 2, yy - size / 2) / r
    light = np.clip(1 - np.hypot(xx - size * 0.36, yy - size * 0.32) / (r * 1.5), 0, 1)
    a = np.zeros((size * SS, size * SS, 4), dtype=np.uint8)
    for i, (lo, hi) in enumerate(((60, 236), (44, 160), (132, 252))):
        a[..., i] = lo + (hi - lo) * light ** 0.9
    a[..., 3] = (dist <= 1) * 255
    img = Image.fromarray(a, "RGBA")
    d = ImageDraw.Draw(img)
    d.ellipse(s(1, 1, size - 1, size - 1), outline=(38, 24, 84, 255), width=2 * SS)
    text(d, (size / 2, size / 2), "ReLU", size // 5, (244, 238, 255))
    return shrink(img)


def rack():
    rng = random.Random(3)
    img, d = canvas(96, 192, (40, 44, 58, 255))
    d.rectangle(s(4, 4, 92, 188), fill=(22, 24, 34))
    for y in range(8, 184, 18):
        d.rectangle(s(7, y, 89, y + 15), fill=(50, 56, 74))
        d.rectangle(s(7, y, 89, y + 1.5), fill=(88, 96, 120))
        for x in range(12, 56, 6):
            d.rectangle(s(x, y + 5, x + 3, y + 12), fill=(24, 27, 38))
        for x in range(62, 86, 7):
            color = rng.choice(((92, 240, 150), (92, 240, 150), (255, 190, 80), (80, 200, 255), (60, 70, 84)))
            d.ellipse(s(x, y + 6, x + 4, y + 10), fill=color)
    return shrink(img)


def terminal(lines, w=208, h=112):
    """A computer screen on a stand, anchored at its feet"""
    img, d = canvas(w, h + 26)
    d.rectangle(s(w / 2 - 12, h - 4, w / 2 + 12, h + 20), fill=(96, 98, 112))
    d.rounded_rectangle(s(w / 2 - 44, h + 16, w / 2 + 44, h + 25.75), 4 * SS, fill=(132, 134, 148))
    d.rounded_rectangle(s(0, 0, w - 0.25, h), 9 * SS, fill=(78, 80, 94))
    d.rounded_rectangle(s(1, 1, w - 1.25, h - 3), 8 * SS, fill=(198, 194, 180))
    d.rounded_rectangle(s(9, 9, w - 9, h - 14), 5 * SS, fill=(14, 28, 30))
    for y in range(12, h - 16, 3):
        d.line(s(12, y, w - 12, y), fill=(18, 38, 38), width=SS)
    d.ellipse(s(w - 20, h - 11, w - 15, h - 6), fill=(92, 240, 150))
    y0 = (h - 5) / 2 - (len(lines) - 1) * 9
    for i, line in enumerate(lines):
        text(d, (17, y0 + i * 18), line, 13, (124, 250, 170), anchor="lm")
    return shrink(img)


def robot():
    img, d = canvas(72, 104)
    body, dark, light = (150, 176, 206), (60, 74, 100), (214, 228, 242)
    d.line(s(36, 4, 36, 18), fill=dark, width=3 * SS)
    d.ellipse(s(31, 0, 41, 10), fill=(255, 120, 96))
    d.rounded_rectangle(s(10, 16, 62, 52), 9 * SS, fill=dark)
    d.rounded_rectangle(s(12, 18, 60, 50), 8 * SS, fill=body)
    d.rounded_rectangle(s(17, 24, 55, 44), 5 * SS, fill=(18, 30, 44))
    for x in (28, 44):
        d.ellipse(s(x - 5, 28, x + 5, 38), fill=CYAN)
    d.arc(s(29, 32, 43, 42), 20, 160, fill=CYAN, width=2 * SS)
    d.rectangle(s(30, 52, 42, 57), fill=dark)
    d.rounded_rectangle(s(14, 56, 58, 90), 7 * SS, fill=dark)
    d.rounded_rectangle(s(16, 58, 56, 88), 6 * SS, fill=body)
    d.rectangle(s(20, 61, 52, 63), fill=light)
    text(d, (36, 75), "5.6", 14, (30, 40, 60))
    for x in (5, 67):
        d.line(s(36 + (x - 36) * 0.7, 62, x, 80), fill=dark, width=5 * SS)
        d.ellipse(s(x - 5, 76, x + 5, 86), fill=body)
    for x in (24, 48):
        d.rounded_rectangle(s(x - 9, 90, x + 9, 103.75), 4 * SS, fill=dark)
    return shrink(img)


def portal():
    """Exit: a doorway into the net"""
    w, h = 112, 104
    img, d = canvas(w, h)
    d.rounded_rectangle(s(4, 0, w - 4, h + 20), 22 * SS, fill=(38, 42, 62, 255))
    d.rounded_rectangle(s(6, 2, w - 6, h + 20), 20 * SS, fill=(176, 186, 206, 255))
    d.rounded_rectangle(s(14, 10, w - 14, h + 20), 15 * SS, fill=(48, 54, 78, 255))
    d.rounded_rectangle(s(19, 27, w - 19, h + 20), 12 * SS, fill=(14, 60, 84, 255))
    for i in range(9):
        t = i / 9
        color = tuple(int(a + (b - a) * t) for a, b in zip((20, 104, 132), (214, 255, 255)))
        d.ellipse(s(w / 2 - 33 * (1 - t), 66 - 34 * (1 - t), w / 2 + 33 * (1 - t), 66 + 36 * (1 - t)),
                  fill=color + (255,))
    text(d, (w / 2, 18.5), "OUTPUT", 11, CYAN)
    for y in range(34, 98, 12):
        for x in (10, w - 10):
            d.ellipse(s(x - 2, y - 2, x + 2, y + 2), fill=(92, 240, 150))
    return shrink(img)


def hatch():
    """Entrance: a drop chute, the penguins appear behind its lower rim"""
    w, h = 104, 72
    img, d = canvas(w, h)
    d.rectangle(s(30, 0, 74, 22), fill=(38, 42, 62, 255))
    for i, color in enumerate(((120, 130, 152), (214, 222, 234), (176, 186, 206), (138, 148, 170))):
        d.rectangle(s(32 + i * 10, 0, 42 + i * 10, 22), fill=color)
    d.polygon([(x * SS, y * SS) for x, y in ((26, 20), (78, 20), (102, 71), (2, 71))], fill=(38, 42, 62, 255))
    d.polygon([(x * SS, y * SS) for x, y in ((28, 22), (76, 22), (98, 69), (6, 69))], fill=(176, 186, 206, 255))
    d.polygon([(x * SS, y * SS) for x, y in ((28, 22), (40, 22), (24, 69), (6, 69))], fill=(214, 222, 234, 255))
    d.rounded_rectangle(s(27, 32, 77, 52), 4 * SS, fill=(18, 30, 44, 255))
    text(d, (w / 2, 42), "INPUT", 13, CYAN)
    d.rectangle(s(2, 64, 102, 71.75), fill=(66, 74, 100, 255))
    for x in range(8, 100, 12):
        d.ellipse(s(x, 66, x + 4, 70), fill=(92, 240, 150))
    return shrink(img)


def network_texture():
    """Tileable background with a faint neural network"""
    size = 512
    rng = random.Random(12)
    base = Image.new("RGB", (size * SS // 2, size * SS // 2), (62, 74, 122))
    k = SS // 2
    nodes = [((i % 6) * 85 + rng.randrange(10, 76), (i // 6) * 85 + rng.randrange(10, 76)) for i in range(36)]
    lines = Image.new("L", base.size, 0)
    dots = Image.new("L", base.size, 0)
    dl, dd = ImageDraw.Draw(lines), ImageDraw.Draw(dots)
    wrapped = [(x + ox, y + oy) for x, y in nodes for ox in (-size, 0, size) for oy in (-size, 0, size)]
    for ox in (-size, 0, size):
        for oy in (-size, 0, size):
            for x, y in nodes:
                x, y = x + ox, y + oy
                near = sorted(wrapped, key=lambda p: (p[0] - x) ** 2 + (p[1] - y) ** 2)[1:5]
                for nx, ny in near:
                    dl.line((x * k, y * k, nx * k, ny * k), fill=70, width=k)
                r = 3 + (nodes.index((x - ox, y - oy)) % 4)
                dd.ellipse(((x - r) * k, (y - r) * k, (x + r) * k, (y + r) * k), fill=130)
    glow = ImageChops.offset(dots, 0, 0)
    tiled = Image.new("L", (base.width * 3, base.height * 3))
    for i in range(9):
        tiled.paste(glow, (i % 3 * base.width, i // 3 * base.height))
    glow = tiled.filter(ImageFilter.GaussianBlur(9 * k)).crop(
        (base.width, base.height, 2 * base.width, 2 * base.height))
    light = Image.new("RGB", base.size, (150, 190, 240))
    for layer, gain in ((lines, 1.0), (glow, 0.9), (dots, 1.0)):
        base.paste(light, (0, 0), layer.point(lambda v, g=gain: int(v * g)))
    return base.resize((size, size), Image.LANCZOS)


def token_stream():
    """Liquid: twelve frames of 64x64, tileable in x"""
    frames = 12
    rng = random.Random(5)
    digits = [(rng.randrange(0, 64), rng.randrange(14, 62, 1), rng.choice("01"), rng.choice((-1, 1)))
              for _ in range(16)]
    sheet = Image.new("RGBA", (64 * frames, 64))
    for f in range(frames):
        img, d = canvas(64, 64)
        phase = 2 * math.pi * f / frames
        top = [6 + 2.6 * math.sin(2 * math.pi * x / 64 * 2 + phase) + 1.6 * math.sin(2 * math.pi * x / 64 - phase)
               for x in range(65)]
        d.polygon([(0, 64 * SS)] + [(x * SS, y * SS) for x, y in enumerate(top)] + [(64 * SS, 64 * SS)],
                  fill=(150, 34, 116, 236))
        for i in range(7):
            d.polygon([(0, 64 * SS)] + [(x * SS, (y + 7 + i * 8) * SS) for x, y in enumerate(top)]
                      + [(64 * SS, 64 * SS)], fill=(150 - i * 15, 34 - i * 3, 116 - i * 7, 236))
        for x, y, digit, speed in digits:
            for ox in (-64, 0, 64):
                text(d, ((x + speed * 64 * f / frames) % 64 + ox, y), digit, 9, (255, 150, 220, 255))
        d.line([(x * SS, y * SS) for x, y in enumerate(top)], fill=(255, 190, 236, 255), width=2 * SS)
        sheet.paste(shrink(img), (64 * f, 0))
    return sheet


def levelset_icon():
    """A penguin on a chip"""
    img, d = canvas(75, 75)
    for i in range(6):
        p = 14 + i * 9
        for box in ((p, 1, p + 4, 74), (1, p, 74, p + 4)):
            d.rectangle(s(*box), fill=(206, 176, 96))
    d.rounded_rectangle(s(8, 8, 67, 67), 5 * SS, fill=(26, 28, 38))
    d.rounded_rectangle(s(10, 10, 65, 65), 4 * SS, fill=(62, 82, 134))
    d.ellipse(s(20, 26, 55, 66), fill=(20, 22, 30))
    d.ellipse(s(23, 13, 52, 41), fill=(20, 22, 30))
    d.ellipse(s(26, 34, 49, 65), fill=(240, 244, 248))
    for x in (32, 43):
        d.ellipse(s(x - 5, 19, x + 5, 31), fill=(240, 244, 248))
        d.ellipse(s(x - 2.5, 22, x + 2.5, 28), fill=(40, 190, 214))
    d.polygon([(v[0] * SS, v[1] * SS) for v in ((31, 30), (44, 30), (37.5, 38))], fill=(246, 176, 56))
    text(d, (37.5, 50), "AI", 14, (62, 82, 134))
    for x in (30, 45):
        d.ellipse(s(x - 7, 61, x + 7, 67), fill=(246, 176, 56))
    return shrink(img)


TOKENS = (("pen", 30), ("gu", 110), ("in", 200), ("the", 150), ("##s", 0), ("42", 45),
          ("null", 220), ("ice", 130), ("walk", 85), ("fish", 170), ("<eos>", 10), ("<pad>", 185))

TERMINALS = {
    "hello": ("> print(\"Hello,", "   World!\")", "Hello, Wall!"),
    "descent": ("loss: 0.300", "stuck in a", "local minimum"),
    "attention": ("Attention(Q,K,V)", "= softmax(...)", "= please stop"),
    "hallucination": ("Which exit is", "real? \"Both!\"", "confidence: 99%"),
    "switch": ("OFF SWITCH", "in the vault ->", "do not press"),
    "paperclips": ("goal: clips++", "side effects:", "[not measured]"),
    "oneshot": ("8 skills, 1 each", "examples: 0", "good luck!"),
}


def main():
    ground, solid, spots = "groundpieces/ground/ai/", "groundpieces/solid/ai/", "hotspots/ai/"

    for w in (64, 128, 256):
        save(pcb(w, 64, w + 1), f"{ground}pcb_top_{w}")
        save(pcb(w, 64, w + 2, top=False), f"{ground}pcb_fill_{w}")
        save(pcb(w, 32, w + 3), f"{ground}pcb_thin_{w}")
    save(pcb(64, 128, 71), f"{ground}pcb_wall")
    save(pcb(128, 64, 72, label="PINGU REV 5.6"), f"{ground}pcb_label")
    save(pcb_slope(128, 64, 73), f"{ground}pcb_slope")
    for i, (word, hue) in enumerate(TOKENS):
        save(token(word, hue), f"{ground}token_{i + 1:02}")
    save(paperclips(256, 128, 1, False), f"{ground}paperclips_block")
    save(paperclips(128, 64, 2, False), f"{ground}paperclips_small")
    save(paperclips(256, 80, 3, True), f"{ground}paperclips_heap")
    save(big_clip(), f"{ground}paperclip")
    save(neuron(96), f"{ground}neuron")

    surface = landscape()
    for i in range(3):
        save(surface.crop((i * 512, 0, (i + 1) * 512, 640)), f"{ground}landscape_{i + 1}")

    save(chip(128, 64, "PING-U 9000", "MADE OF SOLID METAL"), f"{solid}chip_large")
    save(chip(64, 64, "GPU", "HOT"), f"{solid}chip_small")
    save(heatsink(128, 32), f"{solid}heatsink_horiz")
    save(heatsink(32, 128), f"{solid}heatsink_vert")

    save(rack(), f"{spots}rack")
    save(robot(), f"{spots}robot")
    for name, lines in TERMINALS.items():
        save(terminal(lines), f"{spots}terminal_{name}")

    save(portal(), "exits/ai")
    save_sprite("exits/ai", '(image "ai.png")', '(origin "bottom_center")')
    save(hatch(), "entrances/ai")
    save(token_stream(), "liquids/tokens")
    save_sprite("liquids/tokens", '(image "tokens.png")', "(speed 100)", "(loop #t)",
                "(array 12 1)", "(size 64 64)")
    save(network_texture(), "textures/ai_network")
    save(levelset_icon(), "levelsets/ai")


if __name__ == "__main__":
    main()

# EOF #
