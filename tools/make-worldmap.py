#!/usr/bin/env python3
"""Draws the coastlines of the satellite page: Arduino/glyph_worldmap.h.

Reads the lowest-zoom tiles of mobile/maps/world.pmtiles (OpenStreetMap data,
Protomaps build), the map the app already carries, and writes a 1-bit
equirectangular bitmap. Needs Pillow.  Usage: python tools/make-worldmap.py
"""
import gzip, math, os, struct
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
W, H, LAT_TOP, LAT_BOTTOM, SS = 192, 94, 84.0, -80.0, 4

raw = open(os.path.join(HERE, '..', 'mobile', 'maps', 'world.pmtiles'), 'rb').read()
root_off, root_len, _, _, leaf_off, _, data_off, _ = struct.unpack('<8Q', raw[8:72])
unzip = lambda b: gzip.decompress(b) if b[:2] == b'\x1f\x8b' else b

def varints(b, i=0):
    while i < len(b):
        v = s = 0
        while True:
            c = b[i]; i += 1; v |= (c & 127) << s; s += 7
            if c < 128: break
        yield v

def directory(b):
    it = varints(unzip(b)); n = next(it); ids, last = [], 0
    for _ in range(n): last += next(it); ids.append(last)
    runs = [next(it) for _ in range(n)]; lens = [next(it) for _ in range(n)]; offs = []
    for k in range(n):
        v = next(it); offs.append(offs[-1] + lens[k - 1] if v == 0 and k else v - 1)
    return list(zip(ids, runs, lens, offs))

def tile(want):
    entries = directory(raw[root_off:root_off + root_len])
    while True:
        hit = [e for e in entries if e[0] <= want][-1]
        if hit[1] == 0: entries = directory(raw[leaf_off + hit[3]:leaf_off + hit[3] + hit[2]]); continue
        return unzip(raw[data_off + hit[3]:data_off + hit[3] + hit[2]])

def fields(b):
    i = 0
    def vi():
        nonlocal i
        v = s = 0
        while True:
            c = b[i]; i += 1; v |= (c & 127) << s; s += 7
            if c < 128: return v
    while i < len(b):
        k = vi()
        if k & 7 == 0: yield k >> 3, vi()
        elif k & 7 == 2: n = vi(); yield k >> 3, b[i:i + n]; i += n
        elif k & 7 == 5: yield k >> 3, b[i:i + 4]; i += 4
        else: yield k >> 3, b[i:i + 8]; i += 8

def rings(geom):
    g = list(varints(geom)); i = x = y = 0; out, cur = [], []
    while i < len(g):
        cmd, n = g[i] & 7, g[i] >> 3; i += 1
        if cmd == 7: out.append(cur); cur = []; continue
        for _ in range(n):
            x += (g[i] >> 1) ^ -(g[i] & 1); y += (g[i + 1] >> 1) ^ -(g[i + 1] & 1); i += 2
            cur.append((x, y))
    return out

Z = 2
def hilbert(z, x, y):
    acc = sum(4 ** k for k in range(z)); d, n = 0, 1 << z; s = n >> 1
    while s:
        rx, ry = int(bool(x & s)), int(bool(y & s)); d += s * s * ((3 * rx) ^ ry)
        if ry == 0:
            if rx: x, y = n - 1 - x, n - 1 - y
            x, y = y, x
        s >>= 1
    return acc + d

img = Image.new('L', (W * SS, H * SS), 0)
for tx in range(1 << Z):
    for ty in range(1 << Z):
        land = Image.new('L', img.size, 0); draw = ImageDraw.Draw(land)
        box = []
        for f, layer in fields(tile(hilbert(Z, tx, ty))):
            if f != 3: continue
            L = list(fields(layer)); name = [v for k, v in L if k == 1][0]; ext = ([v for k, v in L if k == 5] or [4096])[0]
            if name != b'earth': continue
            def px(p):
                mx, my = (tx + min(max(p[0] / ext, 0), 1)) / (1 << Z), (ty + min(max(p[1] / ext, 0), 1)) / (1 << Z)
                lat = math.degrees(math.atan(math.sinh(math.pi * (1 - 2 * my))))
                return mx * W * SS, (LAT_TOP - lat) / (LAT_TOP - LAT_BOTTOM) * H * SS
            for k, feat in L:
                if k != 2: continue
                F = dict(fields(feat))
                if F.get(3) != 3: continue
                for r in rings(F[4]):
                    if len(r) < 3: continue
                    area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(r, r[1:] + r[:1]))
                    draw.polygon([px(p) for p in r], fill=255 if area > 0 else 0)
        img.paste(255, (0, 0), land)
small = img.resize((W, H), Image.BOX).point(lambda v: 255 if v > 110 else 0)
p = small.load()
inside = lambda x, y: p[x % W, min(max(y, 0), H - 1)] > 0
coast = Image.new('1', (W, H), 0); q = coast.load()
for y in range(H):
    for x in range(W):
        q[x, y] = inside(x, y) and not (inside(x - 1, y) and inside(x + 1, y) and inside(x, y - 1) and inside(x, y + 1))
data = coast.tobytes()
with open(os.path.join(HERE, '..', 'Arduino', 'glyph_worldmap.h'), 'w', newline='\n') as f:
    f.write('// Made by tools/make-worldmap.py from OpenStreetMap data (ODbL): coastlines,\n// equirectangular, a set bit is black. Do not edit by hand.\n#pragma once\n\n')
    f.write(f'static const int WORLD_W = {W}, WORLD_H = {H};\nstatic const float WORLD_TOP = {LAT_TOP}f, WORLD_BOTTOM = {LAT_BOTTOM}f;\n')
    f.write(f'static const uint8_t WORLD_MAP[] PROGMEM = {{\n')
    for i in range(0, len(data), 16): f.write('    ' + ','.join('0x%02X' % b for b in data[i:i + 16]) + ',\n')
    f.write('};\n')
coast.convert('L').point(lambda v: 255 - v).resize((W * 4, H * 4)).save(os.environ.get('WORLDMAP_PREVIEW', os.devnull) or os.devnull, 'PNG')
