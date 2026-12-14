#!/usr/bin/env python3
"""Przykladowe pliki dla Media/Draw/Film Maker: hamster.hpf, hamster-run.hvf, sunset.bmp"""
import struct, sys, math, os
from PIL import Image, ImageDraw

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)
W, H = 78, 22

def dark(c):
    return {8: 0, 9: 1, 10: 2, 11: 3, 12: 4, 13: 5, 14: 6, 15: 7}.get(c, c)

def cell(t, b):
    if t == b: return (0x20, (t << 4) | 7) if t < 8 else (0xDB, t)
    if b < 8: return (0xDF, (b << 4) | t)
    if t < 8: return (0xDC, (t << 4) | b)
    return (0xDF, (dark(b) << 4) | t)

def scene(px, w, h2, sunx=None):
    for y in range(h2):
        for x in range(w):
            if y < h2 * 0.62:
                c = 1 if y < h2 * 0.25 else 9 if y < h2 * 0.5 else 11
            else:
                c = 2 if (x + y) % 7 else 10
            px[y][x] = c
    if sunx is not None:
        for y in range(h2):
            for x in range(w):
                if (x - sunx) ** 2 + ((y - 7) * 1.2) ** 2 < 30: px[y][x] = 14

def to_cells(px, w, h):
    return [[cell(px[2 * r][x], px[2 * r + 1][x]) for x in range(w)] for r in range(h)]

def text(cells, x, y, s, fg, bg=None):
    for i, ch in enumerate(s):
        if 0 <= x + i < len(cells[0]) and 0 <= y < len(cells):
            old = cells[y][x + i]
            b = bg if bg is not None else (old[1] >> 4 if old[0] in (0x20,) else (old[1] >> 4))
            if ch != ' ' or bg is not None:
                cells[y][x + i] = (ord(ch) if isinstance(ch, str) else ch, (dark(b) << 4) | fg)

HAM = ["  (\\_/)  ", " (='.'=) ", ' (")_(") ']

def rle(cells):
    flat = [c for row in cells for c in row]
    out = bytearray(); i = 0
    while i < len(flat):
        k = 1
        while i + k < len(flat) and k < 255 and flat[i + k] == flat[i]: k += 1
        out += bytes([k, flat[i][0], flat[i][1]]); i += k
    return bytes(out)

# ---- obrazek ----
px = [[0] * W for _ in range(H * 2)]
scene(px, W, H * 2, sunx=62)
c = to_cells(px, W, H)
for i, l in enumerate(HAM): text(c, 30, 12 + i, l, 14, 2)
text(c, 26, 2, ' Welcome to Hamster Linux! ', 14, 1)
text(c, 22, 19, ' Draw me with: draw hamster.hpf ', 15, 2)
open(f'{OUT}/hamster.hpf', 'wb').write(b'HPF1' + struct.pack('<HHBB', W, H, 1, 0) + rle(c))

# ---- film: chomik biegnie po trawie ----
frames = []
for f in range(20):
    px = [[0] * W for _ in range(H * 2)]
    scene(px, W, H * 2, sunx=62)
    c = to_cells(px, W, H)
    x = -9 + f * 5
    hop = 1 if f % 2 else 0
    for i, l in enumerate(HAM): text(c, x, 13 - hop + i, l, 14, 2)
    if f % 2: text(c, x + 8, 15, '~', 7)
    text(c, 30, 2, ' Hamster run! ', 14, 1)
    frames.append(c)
data = bytearray(b'HVF1' + struct.pack('<HHHHI', W, H, 150, 0, len(frames)))
for c in frames:
    p = rle(c)
    data += struct.pack('<BBHI', 0, 0, 0, len(p)) + p
open(f'{OUT}/hamster-run.hvf', 'wb').write(bytes(data))

# ---- BMP: zachod slonca ----
im = Image.new('RGB', (320, 200)); d = ImageDraw.Draw(im)
for y in range(130):
    t = y / 130
    d.line([(0, y), (319, y)], fill=(int(30 + 225 * t), int(40 + 100 * t), int(170 * (1 - t) + 40)))
d.ellipse([125, 70, 195, 140], fill=(255, 255, 90))
for y in range(130, 200):
    t = (y - 130) / 70
    d.line([(0, y), (319, y)], fill=(0, int(170 - 90 * t), int(170 - 90 * t)))
for i in range(6):
    yy = 140 + i * 10
    d.line([(160 - 40 + i * 4, yy), (160 + 40 - i * 4, yy)], fill=(255, 255, 90), width=2)
d.polygon([(0, 130), (60, 95), (120, 130)], fill=(40, 40, 40))
d.polygon([(220, 130), (280, 85), (319, 110), (319, 130)], fill=(40, 40, 40))
im.convert('P', palette=Image.ADAPTIVE, colors=256).save(f'{OUT}/sunset.bmp')
print('ok')
