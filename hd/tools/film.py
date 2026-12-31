"""HD films (the introduction and the Logic Factory's logo).

    film.py extract <folder>   every frame of the films as a picture (hd/work/film/<name>/in), and the subtitles'
                               letters from <folder>/ASCUA02.COB
    film.py upscale            the video network, on what is not done yet
    film.py pack <folder>      hd/pack/film/<name>.hdm and hd/pack/fonts/intro.hdf
"""
import io
import os
import struct
import sys
import time
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor

import numpy as np
from PIL import Image

HD = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HD, 'tools'))
import gamefiles as gf  # noqa: E402
import make_fonts  # noqa: E402
import make_pack  # noqa: E402

GAME = os.path.join(os.path.dirname(HD), 'Ascendancy', 'GAME')
WORK = os.path.join(HD, 'work', 'film')
PACK = os.path.join(HD, 'pack', 'film')
MODEL = 'realesr-animevideov3'
FONT_DIR = GAME
K, PAD = 4, 8


def frames(d):
    """The frames of an FLC: (number, indices, palette, changed)."""
    count, w, h = struct.unpack_from('<3H', d, 6)
    px = np.zeros((h, w), np.uint8)
    pal = np.zeros((256, 3), np.uint8)
    pos = 128
    n = 0
    while pos < len(d) and n < count:
        size, magic, chunks = struct.unpack_from('<IHH', d, pos)
        end = pos + size
        if magic != 0xF1FA:
            pos = end
            continue
        p = pos + 16
        for _ in range(chunks):
            csize, kind = struct.unpack_from('<IH', d, p)
            q = p + 6
            if kind == 4:
                i = 0
                packets = struct.unpack_from('<H', d, q)[0]
                q += 2
                for _ in range(packets):
                    i += d[q]
                    m = d[q + 1] or 256
                    # The game's DAC keeps six bits.
                    c = np.frombuffer(d, np.uint8, m * 3, q + 2).reshape(-1, 3) >> 2
                    pal[i:i + m] = (c.astype(int) * 255 // 63)
                    i += m
                    q += 2 + m * 3
            elif kind == 15:
                for y in range(h):
                    q += 1
                    x = 0
                    while x < w:
                        c = struct.unpack_from('b', d, q)[0]
                        if c >= 0:
                            px[y, x:x + c] = d[q + 1]
                            q += 2
                            x += c
                        else:
                            px[y, x:x - c] = np.frombuffer(d, np.uint8, -c, q + 1)
                            q += 1 - c
                            x -= c
            elif kind == 7:
                lines = struct.unpack_from('<H', d, q)[0]
                q += 2
                y = 0
                while lines:
                    c = struct.unpack_from('<h', d, q)[0]
                    q += 2
                    if c < 0:
                        if c & 0x4000:
                            y -= c
                        continue
                    x = 0
                    for _ in range(c):
                        x += d[q]
                        m = struct.unpack_from('b', d, q + 1)[0]
                        q += 2
                        if m >= 0:
                            px[y, x:x + m * 2] = np.frombuffer(d, np.uint8, m * 2, q)
                            q += m * 2
                            x += m * 2
                        else:
                            px[y, x:x - m * 2] = np.tile(np.frombuffer(d, np.uint8, 2, q), -m)
                            q += 2
                            x -= m * 2
                    y += 1
                    lines -= 1
            elif kind == 16:
                px[:] = np.frombuffer(d, np.uint8, w * h, q).reshape(h, w)
            p += csize
        yield n, px, pal
        n += 1
        pos = end


def films():
    files = gf.read_cobs(GAME)
    out = {}
    for name, data in files.items():
        if name.endswith('.flc'):
            out[name.split('\\')[-1][:-4]] = data
    with open(os.path.join(GAME, 'LOGIC.FLC'), 'rb') as f:
        out['logic'] = f.read()
    return files, out


def extract():
    _, all_films = films()
    for name, d in all_films.items():
        folder = os.path.join(WORK, name, 'in')
        os.makedirs(folder, exist_ok=True)
        t = time.time()
        # The part of the screen that the film uses.
        used = None
        for n, px, pal in frames(d):
            on = pal[px].max(2) > 8
            used = on if used is None else used | on
        ys, xs = np.nonzero(used)
        x0, y0, x1, y1 = (int(v) for v in (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
        with open(os.path.join(WORK, name, 'box.txt'), 'w') as f:
            f.write(f'{x0} {y0} {x1 - x0} {y1 - y0}')
        with ThreadPoolExecutor(8) as ex:
            for n, px, pal in frames(d):
                a = np.pad(pal[px][y0:y1, x0:x1], ((PAD, PAD), (PAD, PAD), (0, 0)), mode='edge')
                ex.submit(Image.fromarray(a).save, os.path.join(folder, f'{n:05}.png'), compress_level=1)
        print(name, n + 1, 'frames, picture', (x0, y0, x1, y1), round(time.time() - t, 1), 's', flush=True)
    extract_letters()


def extract_letters():
    # The subtitles' letters: those of the Ukrainian font include the original's.
    out = os.path.join(WORK, 'letters', 'in')
    os.makedirs(out, exist_ok=True)
    for i, g in enumerate(letters()):
        if g.shape[1]:
            Image.fromarray(np.pad(g, ((PAD, PAD), (PAD, PAD), (0, 0)))).save(os.path.join(out, f'{i:05}.png'))


def letters():
    """The glyphs of intro.fnt in the subtitles' colours, over black."""
    d = {**gf.read_cobs(GAME), **gf.read_cobs(FONT_DIR, ('ASCUA02.COB',))}
    pal = np.zeros((256, 3), np.uint8)
    pal[240:256] = gf.palette(d['data\\subfont.pal'])[:16]
    h, tr, glyphs = gf.font(d['data\\intro.fnt'])
    return [np.where((g != tr)[..., None], pal[g], 0).astype(np.uint8) for g in glyphs]


def upscale():
    for name in sorted(os.listdir(WORK)):
        src, dst = os.path.join(WORK, name, 'in'), os.path.join(WORK, name, 'up')
        if not os.path.isdir(src):
            continue
        model = MODEL if name.startswith('intro') else 'realesrgan-x4plus'
        os.makedirs(dst, exist_ok=True)
        names = sorted(os.listdir(src))
        there = [n for n in names if os.path.exists(os.path.join(dst, n))]
        with ProcessPoolExecutor(5) as ex:
            bad = {n for n, b in zip(there, ex.map(make_pack.bad_picture, [(os.path.join(src, n), os.path.join(dst, n))
                                                                           for n in there], chunksize=8)) if b}
        good = set(there) - bad
        print(name, 'there', len(good), 'bad', len(bad), flush=True)
        make_pack.run_network(model, src, dst, [n for n in names if n not in good], size=100, label='film',
                              tile=288 if name.startswith('intro') else 128)


def jpeg(path):
    a = np.array(Image.open(path).convert('RGB'))[PAD * K:-PAD * K, PAD * K:-PAD * K]
    b = io.BytesIO()
    Image.fromarray(a).save(b, 'JPEG', quality=90, subsampling=0)
    return b.getvalue()


def pack():
    """<name>.hdm: "OAHM", u32 frames, x, y, width, height (screen pixels), per frame u64 offset and u32 size, JPEGs."""
    os.makedirs(PACK, exist_ok=True)
    for name in sorted(os.listdir(WORK)):
        up = os.path.join(WORK, name, 'up')
        if not os.path.exists(os.path.join(WORK, name, 'box.txt')):
            continue
        with open(os.path.join(WORK, name, 'box.txt')) as f:
            box = [int(v) for v in f.read().split()]
        names = sorted(os.listdir(os.path.join(WORK, name, 'in')))
        with ThreadPoolExecutor(8) as ex:
            blobs = list(ex.map(jpeg, [os.path.join(up, n) for n in names]))
        pos = 24 + 12 * len(blobs)
        with open(os.path.join(PACK, name + '.hdm'), 'wb') as f:
            f.write(b'OAHM' + struct.pack('<5I', len(blobs), *box))
            for b in blobs:
                f.write(struct.pack('<QI', pos, len(b)))
                pos += len(b)
            for b in blobs:
                f.write(b)
        print(name, len(blobs), 'frames', round(pos / 1e6, 1), 'MB')
    # The letters: a font whose rows are the red, green and blue planes, one after the other.
    glyphs = letters()
    h = glyphs[0].shape[0]
    planes = []
    for i, g in enumerate(glyphs):
        path = os.path.join(WORK, 'letters', 'up', f'{i:05}.png')
        if g.shape[1]:
            a = np.array(Image.open(path).convert('RGB'))[PAD * K:-PAD * K, PAD * K:-PAD * K]
            a = np.where(a.max(2, keepdims=True) < 6, 0, a)
        else:
            a = np.zeros((h * K, 0, 3), np.uint8)
        planes.append(np.vstack([a[..., 0], a[..., 1], a[..., 2]]))
    make_fonts.write('intro', h, 0, 3 * h * K, planes)
    print('letters', len(planes))


if __name__ == '__main__':
    if len(sys.argv) > 2:
        FONT_DIR = sys.argv[2]
    {'extract': extract, 'letters': extract_letters, 'upscale': upscale, 'pack': pack}[sys.argv[1]]()
