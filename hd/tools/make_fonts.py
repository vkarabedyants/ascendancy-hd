"""HD fonts for the pack:  make_fonts.py <folder of the game's .COB files> [ASCUA01.COB ASCUA02.COB]

Each glyph keeps the width and the place of the game's own, so that every text stays where it was. smfont and
bigfont are drawn from an open font (SIL OFL) fitted to the original's cap height, stroke and glyph widths;
glyphs that it has not are smoothed from the original's pixels.

Pack format (.hdf): u32 glyphs, u32 font height, u32 top, u32 rows, a u8 width per glyph (original pixels), then
width*4*rows bytes of coverage per glyph. `rows` go from `top` twin pixels above the cell.
"""
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HD = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HD, 'tools'))
import gamefiles as gf  # noqa: E402

K, S = 4, 8  # the twin's scale, and the oversampling of the drawing
FACE = os.path.join(HD, 'deps', 'fonts', 'robotocondensed_RobotoCondensed.ttf')
BELOW = 3  # twin pixels of the descenders below the cell
# name: cap height and x-height in original pixels, stem in twin pixels
STYLES = {'smfont': (7, 5, 4.6), 'bigfont': (10, 7, 5.0)}
AXES = {}


def face(size, weight, path=FACE):
    if (size, weight, path) not in AXES:
        f = ImageFont.truetype(path, size)
        f.set_variation_by_axes([weight])
        AXES[size, weight, path] = f
    return AXES[size, weight, path]


def drawn(ch, size, weight, path):
    """(coverage, baseline row) of a character's ink, cut to its columns."""
    f = face(size, weight, path)
    im = Image.new('L', (size * 3, size * 2))
    ImageDraw.Draw(im).text((size, int(size * 1.4)), ch, 255, font=f, anchor='ls')
    a = np.array(im)
    xs = np.nonzero(a.any(0))[0]
    return (a[:, xs.min():xs.max() + 1], int(size * 1.4)) if len(xs) else (None, 0)


def cap_size(cap, path):
    """The font size whose H is `cap` pixels tall."""
    a, _ = drawn('H', 1000, 400, path)
    return round(cap * 1000 / a.any(1).sum())


def stem_of(size, weight, path):
    a, _ = drawn('l', size, weight, path)
    return a.shape[1]


def fitted(ch, box, cell_w, cell_h, style, path, squeeze_descender=True):
    cap, xh, stem = style
    u = K * S
    size = cap_size(cap * u, path)
    x0, y0, x1, y1 = box
    want = (x1 - x0) * u
    weight = 400
    for _ in range(4):  # the strokes stay about the same whatever the glyph is stretched by
        a, _ = drawn(ch, size, weight, path)
        sx = min(max(want / a.shape[1], .74), 1.28)
        lo, hi = 100, 900
        while hi - lo > 10:
            mid = (lo + hi) // 2
            lo, hi = (mid, hi) if stem_of(size, mid, path) * sx ** .5 < stem * S else (lo, mid)
        weight = lo
    a, base = drawn(ch, size, weight, path)
    if ch in 'iIlj|!\'.,:;1/\\()[]-"`' and a.shape[1] < want:
        sx = 1.0
    w = max(1, round(a.shape[1] * sx))
    rows = cell_h * u + BELOW * S
    out = np.zeros((rows, cell_w * u), np.float32)
    im = np.array(Image.fromarray(a).resize((w, a.shape[0]), Image.BILINEAR), np.float32)
    # The baseline on the original's; what hangs below is squeezed into the little there is.
    up = im[max(0, base - cap * u - u):base]
    top = cap * u - up.shape[0]
    down = im[base:]
    ink = np.nonzero(down.any(1))[0]
    room = rows - cap * u
    down = down[:ink.max() + 1 if len(ink) else 0]
    if len(ink):
        if down.shape[0] > room:
            down = np.array(Image.fromarray(down).resize((w, room), Image.BILINEAR))
    pic = np.zeros((rows, w), np.float32)
    s0 = max(0, -top)
    pic[max(0, top):cap * u] = up[s0:]
    pic[cap * u:cap * u + down.shape[0]] = down
    # Accents above the capitals come down into the cell.
    over = up[:s0]
    if over.any():
        r = np.nonzero(up.any(1))[0].min()
        whole = np.vstack([up[r:]])
        pic[:cap * u] = np.array(Image.fromarray(whole).resize((w, cap * u), Image.BILINEAR))
    left = round((x0 + x1) / 2 * u - w / 2)
    left = min(max(left, 0), cell_w * u - w) if w <= cell_w * u else 0
    pic = pic[:, :cell_w * u]
    out[:, left:left + pic.shape[1]] = pic
    out = out.reshape(cell_h * K + BELOW, S, cell_w * K, S).mean((1, 3))
    return out.clip(0, 255)


def smoothed(on, below):
    h, w = on.shape
    p = np.pad(on.astype(np.float32), 2)
    im = np.array(Image.fromarray(p).resize((p.shape[1] * K, p.shape[0] * K), Image.BICUBIC))[2 * K:-2 * K, 2 * K:-2 * K]
    return np.vstack([np.clip((im - .5) * 2.5 + .5, 0, 1) * 255, np.zeros((below, w * K))])


def write(name, height, top, rows, glyphs):
    out = os.path.join(HD, 'pack', 'fonts')
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, name + '.hdf'), 'wb') as f:
        f.write(struct.pack('<4I', len(glyphs), height, top, rows))
        f.write(bytes(g.shape[1] // K for g in glyphs))
        for g in glyphs:
            f.write(np.rint(g).astype(np.uint8).tobytes())


def make(name, data, path=FACE):
    h, tr, glyphs = gf.font(data)
    out, own = [], []
    for code, g in enumerate(glyphs):
        on = g != tr
        if not on.any() or g.shape[1] == 0:
            out.append(np.zeros((h * K + BELOW, g.shape[1] * K)))
            continue
        ys, xs = np.nonzero(on)
        box = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)
        ch = bytes([code]).decode('cp1251', 'replace')
        if code < 33 or code == 127 or ch in '\ufffd' or not (ch.isascii() or ch.isalpha()):
            own.append(code)
            out.append(smoothed(on, BELOW))
        else:
            out.append(fitted(ch, box, g.shape[1], h, STYLES[name], path))
    print(name, len(glyphs), 'glyphs,', 'from the pixels:', own)
    return h, out


def sample(text, fonts, out):
    """The original above the new, for viewing."""
    rows = []
    for (data, glyphs) in fonts:
        h, tr, lo = gf.font(data)
        for t in text:
            code = t.encode('cp1251')
            a = np.hstack([np.kron(lo[c] != tr, np.ones((K, K))) * 255 for c in code])
            b = np.hstack([glyphs[c] for c in code])
            rows += [a, b, np.zeros((6, 1))]
    w = max(r.shape[1] for r in rows)
    pic = np.vstack([np.pad(r, ((0, 0), (0, w - r.shape[1]))) for r in rows])
    Image.fromarray(pic.astype(np.uint8)).save(out)


if __name__ == '__main__':
    files = gf.read_cobs(sys.argv[1], sys.argv[2:] or ('ASCEND01.COB', 'ASCEND02.COB'))
    made = []
    for n in ('smfont', 'bigfont'):
        d = files[f'data\\{n}.fnt']
        h, g = make(n, d)
        write(n, h, 0, h * K + BELOW, g)
        made.append((d, g))
    if len(gf.font(made[0][0])[2]) == 256:
        sample(['Галактика: Завантажити гру', 'Їжак, ґанок, єдність 0123456789 (100%)', 'Research Project & jumping quickly!',
                'ЩУКА ЮЛІЯ ФІЛЬМ ЦЕЙ Й'], made, os.path.join(HD, 'work', 'fonts.png'))
