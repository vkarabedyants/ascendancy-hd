"""Reads the original game's archives: COB members, shapes (.shp, .tmp), GIFs, fonts, palettes."""
import io
import os
import re
import struct

import numpy as np
from PIL import Image


# The tools name files and folders after the members: only plain names, no '..', drives or roots.
SAFE_NAME = re.compile(r'(?:[\w-]+[\\/])*[\w-]+(?:\.[\w-]+)*', re.ASCII)


def read_cobs(folder, names=('ASCEND00.COB', 'ASCEND01.COB', 'ASCEND02.COB')):
    files = {}
    for name in names:
        with open(os.path.join(folder, name), 'rb') as f:
            d = f.read()
        n = struct.unpack_from('<I', d)[0]
        offs = struct.unpack_from(f'<{n}I', d, 4 + n * 50)
        for i in range(n):
            key = d[4 + i * 50:54 + i * 50].split(b'\0')[0].decode('latin1').lower()
            if not SAFE_NAME.fullmatch(key):
                raise ValueError(f'{name}: unsafe member name {key!r}')
            end = offs[i + 1] if i + 1 < n else len(d)
            files.setdefault(key, d[offs[i]:end])
    return files


def key_of(name):
    """data\\raceflag.shp -> raceflag_shp, the pack's name of a file."""
    return name.replace('/', '\\').split('\\')[-1].lower().replace('.', '_')


def palette(data):
    p = np.frombuffer(data, np.uint8).reshape(-1, 3).astype(int) * 255 // 63
    out = np.zeros((256, 3), int)
    out[:len(p)] = p
    return out


def shapes(data):
    """The frames of a shape table: (x0, y0, indices int16 with -1 transparent), None for the empty ones."""
    out = []
    for i in range(struct.unpack_from('<I', data, 4)[0]):
        o = struct.unpack_from('<I', data, 8 + i * 8)[0]
        x0, y0, x1, y1 = struct.unpack_from('<4i', data, o + 8)
        w, h = x1 - x0 + 1, y1 - y0 + 1
        if w <= 0 or h <= 0 or w > 4096 or h > 4096 or max(x0, y0) >= 0x40000000:
            out.append(None)
            continue
        px = np.full((h, w), -1, np.int16)
        p = o + 24
        for y in range(h):
            x = 0
            while True:
                b = data[p]
                p += 1
                n = b >> 1
                if n == 0:
                    if b == 0:
                        break
                    x += data[p]
                    p += 1
                elif b & 1:
                    px[y, x:x + n] = np.frombuffer(data, np.uint8, n, p)[:max(0, w - x)]
                    x += n
                    p += n
                else:
                    px[y, x:x + n] = data[p]
                    p += 1
                    x += n
        out.append((x0, y0, px) if (px >= 0).any() else None)
    return out


def gif(data):
    im = Image.open(io.BytesIO(data))
    return (0, 0, np.array(im).astype(np.int16)), palette_of_gif(im)


def palette_of_gif(im):
    p = np.array(im.getpalette('RGB'), int).reshape(-1, 3)
    out = np.zeros((256, 3), int)
    out[:len(p)] = p
    return out


def font(data):
    """(height, transparent, [glyph pixels])"""
    n, h, tr = struct.unpack_from('<3I', data, 4)
    glyphs = []
    for o in struct.unpack_from(f'<{n}I', data, 16):
        w = struct.unpack_from('<I', data, o)[0]
        glyphs.append(np.frombuffer(data, np.uint8, w * h, o + 4).reshape(h, w))
    return h, tr, glyphs
