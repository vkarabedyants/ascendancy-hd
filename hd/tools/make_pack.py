"""Makes the HD art pack from the player's own copy of the game.

    python make_pack.py extract [file..]   hd/work/lo, the inputs of the networks and the plan (plan.json)
    python make_pack.py upscale [group..]  runs Real-ESRGAN on what is not done yet
    python make_pack.py pack [file..]      writes hd/pack (frames, fonts, manifest.json)
    python make_pack.py check              every frame of the game has its picture, in place and in colour

The pictures are derived from the original game: the pack stays on this
computer, it is never distributed.
"""
import io
import json
import os
import struct
import subprocess
import sys
import time
import zlib
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image

HD = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HD, 'tools'))
import blasts  # noqa: E402
import gamefiles as gf  # noqa: E402
import lights  # noqa: E402
import pointers  # noqa: E402

GAME = os.path.join(os.path.dirname(HD), 'Ascendancy', 'GAME')
WORK = os.path.join(HD, 'work')
PACK = os.path.join(HD, 'pack')
ESRGAN = os.path.join(HD, 'toolchain', 'esrgan')
K = 4
PAD = 8

PHOTO = 'realesrgan-x4plus'  # pictures
CLEAN = 'realesr-animevideov3'  # outlines, masks, flat signs
# Not named by the game's code nor its texts.
UNUSED = {'2savegam_shp', '4loadgam_shp'}


def group_of(key, w, h, race_share):
    if key in UNUSED:
        return 'unused'
    if key in blasts.FILES:
        return 'blast'
    if key in lights.GROUPS:
        return lights.GROUPS[key]
    if key in ('cos_star_shp',):
        return 'star'
    if key in ('cos_ship_shp', 'shipicon_shp'):
        return 'icon'
    if race_share > 0.4:
        return 'race'
    if key.startswith('planal'):
        return 'surface'
    if key == 'planets_shp':
        return 'planet'
    return 'picture'


def grow(rgb, known, passes=PAD + 4):
    """Spreads the known colours over the unknown pixels around them."""
    rgb = rgb.astype(float)
    known = known.copy()
    for _ in range(passes):
        if known.all():
            break
        p = np.pad(rgb * known[..., None], ((1, 1), (1, 1), (0, 0)))
        q = np.pad(known.astype(float), 1)
        s, n = 0, 0
        for dy in (0, 1, 2):
            for dx in (0, 1, 2):
                s = s + p[dy:p.shape[0] - 2 + dy, dx:p.shape[1] - 2 + dx]
                n = n + q[dy:q.shape[0] - 2 + dy, dx:q.shape[1] - 2 + dx]
        new = ~known & (n > 0)
        rgb[new] = (s / np.maximum(n, 1)[..., None])[new]
        known |= new
    if not known.all() and known.any():
        rgb[~known] = rgb[known].mean(0)
    return rgb


def padded(rgb):
    return np.pad(rgb, ((PAD, PAD), (PAD, PAD), (0, 0)), mode='edge').clip(0, 255).astype(np.uint8)


def load_game():
    files = gf.read_cobs(GAME)
    pal = gf.palette(files['data\\game.pal'])
    logo_pal = gf.palette(files['data\\logo.pal'])
    frames = {}
    for name, data in files.items():
        key = gf.key_of(name)
        if name.endswith(('.shp', '.tmp')):
            frames[key] = gf.shapes(data)
        elif name.endswith('.gif'):
            frames[key] = [gf.gif(data)[0]]
    return files, pal, logo_pal, frames


def extract(only=()):
    _, pal, logo_pal, frames = load_game()
    plan = []
    if only:
        with open(os.path.join(WORK, 'plan.json')) as f:
            plan = [p for p in json.load(f) if not p['file'].startswith(tuple(only))]
        frames = {k: v for k, v in frames.items() if k.startswith(tuple(only))}
    for d in ('lo', f'in/{PHOTO}', f'in/{CLEAN}'):
        os.makedirs(os.path.join(WORK, d), exist_ok=True)

    def save(model, name, rgb):
        Image.fromarray(padded(rgb)).save(os.path.join(WORK, 'in', model, name + '.png'), compress_level=1)

    for key, table in sorted(frames.items()):
        colors = logo_pal if key == 'logo_gif' else pal
        for i, f in enumerate(table):
            if f is None:
                plan.append({'file': key, 'frame': i, 'group': 'empty'})
                continue
            x0, y0, px = f
            h, w = px.shape
            on = px >= 0
            rgb = colors[px.clip(0)]
            race = on & (px >= 16) & (px <= 19)
            group = 'pointer' if (key, i) in pointers.FRAMES else group_of(key, w, h, race.sum() / on.sum())
            name = f'{key}__{i}'
            plan.append({'file': key, 'frame': i, 'group': group, 'w': w, 'h': h, 'x0': x0, 'y0': y0,
                         'alpha': bool(not on.all()), 'race': round(float(race.sum() / on.sum()), 3)})
            Image.fromarray(np.dstack([rgb, on * 255]).astype(np.uint8)).save(
                os.path.join(WORK, 'lo', name + '.png'), compress_level=1)
            if group in ('unused', 'star', 'icon', 'planet', 'sun', 'pointer'):
                continue
            if group in ('blast', 'galaxy', 'bolt'):  # light on black, without the dithering
                clean = undithered(np.pad(rgb * on[..., None], ((PAD, PAD), (PAD, PAD), (0, 0))).astype(float))
                clean = clean + .6 * (clean - blur(clean, 1))
                Image.fromarray(clean.clip(0, 255).astype(np.uint8)).save(
                    os.path.join(WORK, 'in', PHOTO, name + '.l.png'), compress_level=1)
                continue
            if not on.all():
                m = np.pad((on * 255)[..., None].repeat(3, 2), ((PAD, PAD), (PAD, PAD), (0, 0)))
                Image.fromarray(m.astype(np.uint8)).save(
                    os.path.join(WORK, 'in', CLEAN, name + '.a.png'), compress_level=1)
            if group == 'race':
                rest = on & ~race
                save(CLEAN, name + '.b', grow(rgb, rest, 40) if rest.any() else rgb * 0)
                m = np.pad((race * 255)[..., None].repeat(3, 2), ((PAD, PAD), (PAD, PAD), (0, 0)))
                Image.fromarray(m.astype(np.uint8)).save(
                    os.path.join(WORK, 'in', CLEAN, name + '.m.png'), compress_level=1)
                shade = ((px.clip(16, 19) - 16) * 85)[..., None].repeat(3, 2)
                save(CLEAN, name + '.s', grow(shade, race, 40))
            elif group == 'surface':
                # The network draws the dots of the dithering as relief: they go first, and the edges are made firm.
                clean = undithered(grow(rgb, on))
                save(PHOTO, name + '.u', clean + .8 * (clean - blur(clean, 1)))
            else:
                save(PHOTO, name, grow(rgb, on))
    plan.sort(key=lambda p: (p['file'], p['frame']))
    with open(os.path.join(WORK, 'plan.json'), 'w') as f:
        json.dump(plan, f)
    n = [p for p in plan if p['group'] != 'empty']
    print(len(plan), 'frames,', len(n), 'to draw,', round(sum(p['w'] * p['h'] for p in n) / 1e6, 1), 'Mpx')
    count = {}
    for p in plan:
        count[p['group']] = count.get(p['group'], 0) + 1
    print(count)


def bad_picture(job):
    """Whether an enlarged picture is not that of its source: a reset of the graphics driver leaves rubbish."""
    src, dst = job
    try:
        a = np.array(Image.open(src).convert('RGB')).astype(float)
        b = np.array(Image.open(dst).convert('RGB')).astype(float)
    except OSError:
        return True
    if b.shape[0] != a.shape[0] * K or b.shape[1] != a.shape[1] * K:
        return True
    b = b.reshape(a.shape[0], K, a.shape[1], K, 3).mean((1, 3))
    off = np.abs(blur(b, 2) - blur(a, 2)).max(2)
    if blur(np.abs(blur(b, 1) - blur(a, 1)), 1).mean() <= 9 and blur(off, 3).max() <= 48:
        return False
    # Far in colour: the same picture, only with more contrast, or another one.
    x, y = blur(a, 2).ravel(), blur(b, 2).ravel()
    return not (x.std() > 1 and y.std() > 1 and np.corrcoef(x, y)[0, 1] > .9)


def run_network(model, src, dst, names, scale=4, size=60, label='', tile=128):
    """Real-ESRGAN over pictures of the folder `src`, in batches, each result checked; bad ones are made again."""
    os.makedirs(dst, exist_ok=True)
    batch = os.path.join(WORK, 'batch-' + label if label else 'batch')
    os.makedirs(batch, exist_ok=True)
    done = 0
    queue = list(names)
    tries = {}
    failures = []
    while queue:
        part, queue = queue[:size], queue[size:]
        for n in os.listdir(batch):
            os.remove(os.path.join(batch, n))
        for n in part:
            os.link(os.path.join(src, n), os.path.join(batch, n))
        t = time.time()
        r = subprocess.run([os.path.join(ESRGAN, 'realesrgan-ncnn-vulkan.exe'), '-i', batch, '-o', dst, '-n', model,
                            '-s', str(scale), '-t', str(tile), '-j', '1:1:2', '-m', os.path.join(ESRGAN, 'models')],
                           capture_output=True, text=True, errors='replace')
        with ProcessPoolExecutor(3) as ex:
            bad = [n for n, b in zip(part, ex.map(bad_picture, [(os.path.join(src, n), os.path.join(dst, n))
                                                                for n in part])) if b]
        for n in bad:
            if os.path.exists(os.path.join(dst, n)):
                os.remove(os.path.join(dst, n))
            tries[n] = tries.get(n, 0) + 1
        given_up = [n for n in bad if tries[n] > 2]
        failures += given_up
        queue += [n for n in bad if tries[n] <= 2]
        if bad:
            tile = max(64, tile - 32)
        done += len(part) - len(bad)
        failed = [x for x in r.stderr.splitlines() if 'fail' in x.lower()][:1]
        print(model, done, '/', len(names), round(time.time() - t, 1), 's', f'bad {len(bad)} {failed}' if bad else '',
              flush=True)
    if failures:
        print(model, 'cannot draw', *failures)
    return failures


def upscale(models=(CLEAN, PHOTO), prefixes=()):
    for model in models:
        src = os.path.join(WORK, 'in', model)
        dst = os.path.join(WORK, 'up', model)
        os.makedirs(dst, exist_ok=True)
        names = [n for n in sorted(os.listdir(src)) if not prefixes or n.startswith(tuple(prefixes))]
        there = [n for n in names if os.path.exists(os.path.join(dst, n))]
        with ProcessPoolExecutor(5) as ex:
            bad = [n for n, b in zip(there, ex.map(bad_picture, [(os.path.join(src, n), os.path.join(dst, n))
                                                                 for n in there], chunksize=8)) if b]
        for n in bad:
            os.remove(os.path.join(dst, n))
        good = set(there) - set(bad)
        print(model, 'there', len(good), 'bad', len(bad), flush=True)
        run_network(model, src, dst, [n for n in names if n not in good])


def up(model, name):
    a = np.array(Image.open(os.path.join(WORK, 'up', model, name + '.png')).convert('RGB'))
    p = PAD * K
    return a[p:-p, p:-p]


def smooth_up(a, method=Image.BICUBIC):
    """Enlarges a uint8 or float plane or picture with a plain filter."""
    if a.ndim == 3:
        return np.dstack([smooth_up(a[..., k], method) for k in range(a.shape[2])])
    im = Image.fromarray(a.astype(np.float32), 'F')
    return np.array(im.resize((a.shape[1] * K, a.shape[0] * K), method))


def blur(a, r):
    """A box-like blur of radius r over a float picture."""
    if r <= 0:
        return a
    n = 2 * r + 1
    p = np.pad(a, ((r + 1, r), (r + 1, r)) + ((0, 0),) * (a.ndim - 2), mode='edge')
    c = p.cumsum(0).cumsum(1)
    return (c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]) / (n * n)


def draw_icon(px):
    """A sign of a few pixels: its outline smoothed (shade 0..3 kept)."""
    on = px >= 0
    big = smooth_up(np.pad(on, 2).astype(float), Image.BICUBIC)[2 * K:-2 * K, 2 * K:-2 * K]
    return np.clip((big - .5) * 2.2 + .5, 0, 1) * 255


def undithered(a):
    """Without the checkered dots that mixed the 256 colours: a small binomial filter."""
    p = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode='edge')
    v = (p[:-2] + 2 * p[1:-1] + p[2:]) / 4
    return (v[:, :-2] + 2 * v[:, 1:-1] + v[:, 2:]) / 4


def surface(name, lo):
    """A planet's ground: the network's drawing of the original without its dithering, and fine grain that the
    original's resolution could not show."""
    b = up(PHOTO, name + '.u').astype(float)
    broad = blur(b, 14)
    relief = b - broad
    rng = np.random.default_rng(zlib.crc32(name.encode()))
    shape = b.shape[:2]
    grain = np.zeros(shape)
    for r, k in ((0, .5), (1, 1.), (2, 1.), (4, .9), (7, .7)):
        n = blur(blur(rng.normal(0, 1, shape), r), r)
        grain += n / n.std() * k
    grain /= grain.std()
    # As strong as the ground's own relief around, in the ground's colour.
    strength = np.sqrt(np.maximum(blur((relief ** 2).mean(2), 16), 0))
    light = np.maximum(broad.mean(2), 1)
    out = broad + relief * 1.35 + (grain * np.clip(strength * .5, 0, 9))[..., None] * (broad / light[..., None])
    return out


def planet(p):
    """A planet of the System Display: the game has the same picture four times larger for the planet's screen."""
    kind, size = divmod(p['frame'], 5)
    big = np.array(Image.open(os.path.join(WORK, 'lo', f'planal{kind:02}_shp__{size}.png')).convert('RGBA'))
    on = big[..., 3] > 0
    clean = undithered(grow(big[..., :3], on))
    rgb = clean + .5 * (clean - blur(clean, 1))
    # The original's disc has the steps of its pixels, flat at the top and the sides: a true one of its size.
    (cy, cx), r = middle(on.astype(float)), np.sqrt(on.sum() / np.pi)
    y, x = np.mgrid[0:on.shape[0], 0:on.shape[1]]
    alpha = (r - np.hypot(y - cy, x - cx) + .5).clip(0, 1) * 255
    size = (p['w'] * K, p['h'] * K)
    fit = lambda a: np.array(Image.fromarray(a.astype(np.float32)).resize(size, Image.BICUBIC))
    return np.dstack([fit(rgb[..., k]) for k in range(3)]), fit(alpha).clip(0, 255)


def disc(rgb, on):
    """A ball's picture with a true circle of the original's area for its edge.

    The original's edge has steps, whose dark pixels the network keeps: the last ones take the colours from within."""
    (cy, cx), r = (middle(on.astype(float)) + .5) * K - .5, np.sqrt(on.sum() / np.pi) * K
    y, x = np.mgrid[0:on.shape[0] * K, 0:on.shape[1] * K]
    far = np.hypot(y - cy, x - cx)
    edge = r - 2 * K  # beyond it, a mirror of what is before it
    back = np.where(far > edge, 2 * edge - far, far).clip(0) / np.maximum(far, 1)
    sy = np.clip(cy + (y - cy) * back, 0, rgb.shape[0] - 1.001)
    sx = np.clip(cx + (x - cx) * back, 0, rgb.shape[1] - 1.001)
    iy, ix = sy.astype(int), sx.astype(int)
    fy, fx = (sy - iy)[..., None], (sx - ix)[..., None]
    out = (rgb[iy, ix] * (1 - fx) + rgb[iy, ix + 1] * fx) * (1 - fy) + \
          (rgb[iy + 1, ix] * (1 - fx) + rgb[iy + 1, ix + 1] * fx) * fy
    return out, (r - far + .5).clip(0, 1) * 255


# The pictures of things that stand on a slab, a diamond seen from the side.
SLABS = ('planitem_shp', 'gizmos_shp')


def rims(rgb, alpha, on):
    """The lower edges of a slab: steps of two pixels in the original, which the network turns into teeth.

    There the picture is averaged along the edge over one step, so that the edge and its light line are straight."""
    h, w = on.shape
    low = np.where(on.any(0), h - 1 - np.argmax(on[::-1], 0), -99).astype(float)
    rgb, alpha = rgb.astype(float), alpha.astype(float)
    y, x = np.mgrid[0:h * K, 0:w * K]
    for slope in (.5, -.5):
        # The columns where the lowest pixels go down (up) by one every two.
        here = np.zeros(w, bool)
        for c in range(w - 8):
            part = low[c:c + 9]
            if part.min() >= 0 and np.abs(part - part[4] - slope * (np.arange(9) - 4)).max() <= .8:
                here[c + 1:c + 8] = True
        if here.sum() < 10:
            continue
        # The line of the edge through them, in the twin's pixels.
        cols = np.nonzero(here)[0]
        base = np.median(low[cols] - slope * cols)
        edge = ((base + 1) + slope * ((x + .5) / K)) * K - (y + .5)  # how far above the edge
        near = np.clip(1.4 - np.abs(edge - 3) / 9, 0, 1) * np.repeat(blur_row(here), K)[None]
        a, c = np.zeros(alpha.shape), np.zeros(rgb.shape)
        for t in range(-K, K):
            dy = slope * (t + .5)
            k = int(np.floor(dy))
            for n, part in ((k, 1 - (dy - k)), (k + 1, dy - k)):
                moved = lambda p: np.roll(np.pad(p, ((8, 8), (8, 8)) + ((0, 0),) * (p.ndim - 2), mode='edge'),
                                          (-n, -t), (0, 1))[8:-8, 8:-8]
                one = moved(alpha) * part / (2 * K)
                a += one
                c += one[..., None] * moved(rgb)
        c /= np.maximum(a, 1e-3)[..., None]
        near = near * (a > 1)
        rgb += (c - rgb) * near[..., None]
        alpha += (a - alpha) * near
    return rgb, alpha


def blur_row(on):
    """1 inside a run of columns, falling to 0 at its ends."""
    a = np.pad(on.astype(float), 2, mode='edge')
    return np.minimum.reduce([a[k:len(a) - 4 + k] for k in range(5)]) * .6 + on * .4


def middle(a):
    y, x = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    return np.array([(a * y).sum(), (a * x).sum()]) / a.sum()


def settle(rgb, alpha, on):
    """Moves a picture to where the original has it, by whole pixels of the twin."""
    dy, dx = np.rint((middle(on.astype(float)) + .5) * K - middle(alpha) - .5).astype(int)
    out = []
    for a in (rgb, alpha):
        a = np.roll(a, (dy, dx), (0, 1))
        if a.ndim == 2:  # nothing comes back in on the other side
            a[:max(0, dy)] = 0
            a[a.shape[0] + min(0, dy):] = 0
            a[:, :max(0, dx)] = 0
            a[:, a.shape[1] + min(0, dx):] = 0
        out.append(a)
    return out


def keep_sparks(alpha, on):
    """Lone pixels that the smoothing of the outline wiped (sparks, debris): small round dots."""
    h, w = on.shape
    lost = on & (alpha.reshape(h, K, w, K).mean((1, 3)) < 90)
    if not lost.any():
        return alpha
    t = np.arange(3 * K) - (3 * K - 1) / 2
    dot = np.clip(2.7 - np.hypot(t[:, None], t[None]), 0, 1) * 255
    pic = np.pad(alpha, K)
    for y, x in zip(*np.nonzero(lost)):
        part = pic[y * K:(y + 3) * K, x * K:(x + 3) * K]
        np.maximum(part, dot, out=part)
    return pic[K:-K, K:-K]


# The pictures with a sky of their own.
STARRY = ('_tmp', '_gif', '17np_shp', '10status_shp', 'help_shp')


def specks(rgb, lo, on):
    """Stars of a single pixel, which the network takes for noise and wipes, are drawn again as small dots of light.

    Only for the pictures with a sky: elsewhere the lone pixels are dithering, and came back as coloured dots."""
    h, w = lo.shape[:2]
    rgb = np.asarray(rgb).astype(float)
    p = np.pad(lo, ((1, 1), (1, 1), (0, 0)), mode='edge')
    around = np.stack([p[1 + dy:h + 1 + dy, 1 + dx:w + 1 + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx])
    light = around.max(3)
    base = np.median(around, 0)
    alone = on & (lo.max(2) - np.sort(light, 0)[-2] > 18) & (np.sort(light, 0)[-2] < 48)
    lost = np.maximum(lo - rgb.reshape(h, K, w, K, 3).mean((1, 3)), 0)
    alone &= lost.max(2) > .3 * (lo - base).max(2)
    if not alone.any():
        return rgb
    t = np.arange(3 * K) - (3 * K - 1) / 2
    g = np.exp(-(t ** 2) / (2 * 1.15 ** 2))
    g = np.outer(g, g)
    g *= K * K / g.sum()
    pic = np.pad(rgb, ((K, K), (K, K), (0, 0)))
    for y, x in zip(*np.nonzero(alone)):
        pic[y * K:(y + 3) * K, x * K:(x + 3) * K] += g[..., None] * lost[y, x]
    return pic[K:-K, K:-K]


def picture(p, lo_dir=os.path.join(WORK, 'lo')):
    """(rgb, alpha or None, matte or None, shade or None) of a planned frame, uint8 planes."""
    name = f"{p['file']}__{p['frame']}"
    lo = np.array(Image.open(os.path.join(lo_dir, name + '.png')).convert('RGBA'))
    on = lo[..., 3] > 0
    alpha = matte = shade = None
    g = p['group']
    if g in ('star', 'icon', 'sun', 'galaxy', 'bolt', 'pointer', 'ball'):
        return None
    if g == 'planet':
        rgb, alpha = planet(p)
        rgb, alpha = settle(rgb, alpha, on)
        return true_colours(rgb, grow(lo[..., :3], on)), alpha, None, None
    if p['alpha']:
        a = up(CLEAN, name + '.a')[..., 1].astype(float)
        alpha = ((a - 128) * 1.25 + 128).clip(0, 255)
        alpha[alpha < 6] = 0
        alpha[alpha > 249] = 255
        alpha = keep_sparks(alpha, on)
    if g == 'race':
        rgb = up(CLEAN, name + '.b')
        m = up(CLEAN, name + '.m')[..., 1].astype(float)
        matte = ((m - 128) * 1.25 + 128).clip(0, 255)
        shade = up(CLEAN, name + '.s')[..., 1]
        race = np.array(on)
        if p['race'] == 1.0:
            matte[:] = 255
        del race
    elif g == 'surface':
        rgb = surface(name, grow(lo[..., :3], on))
    else:
        rgb = up(PHOTO, name)
        if p['file'].endswith(STARRY):
            rgb = specks(rgb, lo[..., :3].astype(float), on)
    if g != 'race':
        rgb = true_colours(rgb, grow(lo[..., :3], on))
    if g == 'surface':
        rgb, alpha = disc(rgb, on)
    if p['file'] in SLABS and alpha is not None:
        rgb, alpha = rims(rgb, alpha, on)
        rgb, alpha = rgb.clip(0, 255), alpha.clip(0, 255)
    return rgb, alpha, matte, shade


def true_colours(rgb, lo):
    """The network shifts colours a little: the broad ones are put back to the original's."""
    rgb = np.asarray(rgb).astype(float)
    h, w = lo.shape[:2]
    off = blur(blur(lo - rgb.reshape(h, K, w, K, 3).mean((1, 3)), 2), 2)
    return rgb + smooth_up(off, Image.BILINEAR)


def u8(a):
    a = np.asarray(a)
    if not np.isfinite(a).all():
        raise ValueError('not a number in a picture')
    return a.clip(0, 255).astype(np.uint8)


def encode_frame(rgb, alpha, matte, shade):
    h, w = rgb.shape[:2]
    rgb = u8(rgb)
    strips = 4 if w * h > 1_000_000 else 1
    rows = (h + strips - 1) // strips
    out = [struct.pack('<4I', w, h, (1 if alpha is not None else 0) | (2 if matte is not None else 0), strips)]
    for s in range(strips):
        b = io.BytesIO()
        im = Image.fromarray(rgb[s * rows:(s + 1) * rows])
        if w * h <= 40_000 or matte is not None:
            im.save(b, 'PNG', compress_level=6)
        else:
            im.save(b, 'JPEG', quality=95, subsampling=0)
        out += [struct.pack('<I', b.tell()), b.getvalue()]
    for plane in (alpha, matte, shade):
        if plane is not None:
            z = zlib.compress(u8(plane).tobytes(), 6)
            out += [struct.pack('<I', len(z)), z]
    return b''.join(out)


def write_frames(key, blobs, version=1):
    os.makedirs(os.path.join(PACK, 'frames'), exist_ok=True)
    table, pos = [], 12 + 12 * len(blobs)
    for b in blobs:
        table.append(struct.pack('<QI', pos if b else 0, len(b)))
        pos += len(b)
    path = os.path.join(PACK, 'frames', key + '.hdp')
    with open(path + '.new', 'wb') as f:
        f.write(b'OAHD' + struct.pack('<2I', version, len(blobs)) + b''.join(table) + b''.join(blobs))
    os.replace(path + '.new', path)
    return pos


def blast_of(key, plan):
    return blasts.Blast(key, [None if p['group'] == 'empty' else
                              (p['x0'], p['y0'], up(PHOTO, f"{key}__{p['frame']}.l").astype(np.float32)) for p in plan])


def blast_frame(job):
    """The pictures of a frame of an explosion, one for each moment."""
    key, plan, i = job
    if plan[i]['group'] == 'empty':
        return [b''] * blasts.MOMENTS
    b = blast_of(key, plan)
    return [blasts.encode(b.picture(i, step)[2]) for step in range(blasts.MOMENTS)]


def shining(p, px, pal):
    """A frame of what gives light (`lights.py`)."""
    on, lo = px >= 0, pal[px.clip(0)].astype(float)
    group, number = p['group'], p['frame']
    if group == 'star' and number == 52:  # the question mark
        return encode_frame(smooth_up(grow(lo, on), Image.BICUBIC), draw_icon(px), None, None)
    if group == 'star':
        drawn = lights.map_star(lo, on)
    elif group == 'sun':
        drawn = lights.sun(number, lo, on)
    else:
        big = up(PHOTO, f"{p['file']}__{number}.l").astype(np.float32)
        drawn = lights.galaxy(number, lo, on, big) if group == 'galaxy' else lights.bolt(big)
    return b'' if drawn is None else lights.encode(drawn)


def pack_file(job):
    key, plan, pal, drawn = job
    blobs = []
    for p in plan:
        if p['group'] in ('empty', 'unused'):
            blobs.append(b'')
            continue
        if p['group'] in ('star', 'sun', 'galaxy', 'bolt'):
            blobs.append(shining(p, drawn[p['frame']], pal))
            continue
        if p['group'] == 'ball':
            look = [(pal[q.clip(0)] * (q >= 0)[..., None]).astype(float) for q in (drawn[p['frame']], drawn[p['frame'] % 2])]
            big = up(PHOTO, f"{key}__{p['frame']}")
            blobs.append(encode_frame(*lights.ball(p['frame'], look[0], drawn[p['frame']] >= 0, big, look[1]), None, None))
            continue
        if p['group'] == 'pointer':
            blobs.append(encode_frame(*pointers.draw(key, p['frame'], p['w'], p['h']), None, None))
            continue
        if p['group'] == 'icon':
            px = drawn[p['frame']]
            a = draw_icon(px)
            race = (px >= 16) & (px <= 19)
            rgb = smooth_up(grow(pal[px.clip(0)], px >= 0), Image.BICUBIC)
            if race.any():
                s = smooth_up(grow(((px.clip(16, 19) - 16) * 85)[..., None].repeat(3, 2), race, 20)[..., 0])
                m = np.full(a.shape, 255.) if race.sum() == (px >= 0).sum() else \
                    np.clip((smooth_up(race.astype(float)) - .5) * 2.2 + .5, 0, 1) * 255
                blobs.append(encode_frame(rgb, a, m, s))
            else:
                blobs.append(encode_frame(rgb, a, None, None))
            continue
        try:
            blobs.append(encode_frame(*picture(p)))
        except (ValueError, OSError) as e:
            raise RuntimeError(f"{key} {p['frame']}: {e}") from e
    return key, write_frames(key, blobs)


METHOD = {'picture': PHOTO, 'surface': PHOTO + ' without the dithering, + grain', 'race': CLEAN + ', race matte',
          'planet': "the game's own picture of the planet's screen, four times larger",
          'blast': PHOTO + ' without the dithering, as light; flames, sparks, glow and the pictures between drawn',
          'sun': "drawn as light: the original's broad colours, grain, corona",
          'galaxy': PHOTO + ' without the dithering, as light; dust and small stars drawn',
          'bolt': PHOTO + ' without the dithering, as light with a glow',
          'star': 'drawn as light', 'icon': 'drawn (smoothed outline)', 'pointer': 'drawn',
          'ball': "drawn from the original's colours; the beacon: " + PHOTO,
          'unused': 'left out: never shown',
          'empty': 'no pixels in the original'}


def read_plan():
    with open(os.path.join(WORK, 'plan.json')) as f:
        plan = json.load(f)
    files = {}
    for p in plan:
        files.setdefault(p['file'], []).append(p)
    return files


def pack(only=()):
    files = read_plan()
    _, pal, _, frames = load_game()
    jobs, moving = [], []
    for key, plan in files.items():
        if only and not key.startswith(tuple(only)):
            continue
        if key in blasts.FILES:
            moving += [(key, plan, i) for i in range(len(plan))]
            continue
        need = any(p['group'] in ('star', 'icon', 'sun', 'galaxy', 'bolt', 'pointer', 'ball') for p in plan)
        jobs.append((key, plan, pal, [None if f is None else f[2] for f in frames[key]] if need else None))
    total = 0
    with ProcessPoolExecutor(6) as ex:
        for _, n in ex.map(pack_file, jobs):
            total += n
        done = {}
        for (key, plan, _), pictures in zip(moving, ex.map(blast_frame, moving)):
            done.setdefault(key, []).append(pictures)
            if len(done[key]) == len(plan):  # all the first moments, all the second ones...
                rows = done.pop(key)
                n = write_frames(key, [p[step] for step in range(blasts.MOMENTS) for p in rows], 2)
                total += n
                print(key, round(n / 1e6, 1), 'MB', flush=True)
    print(len(jobs) + len({m[0] for m in moving}), 'files', round(total / 1e6, 1), 'MB')
    manifest = {'scale': K, 'source': "the player's own copy of Ascendancy (1995): derived pictures, not for distribution",
                'files': {k: [{**{a: b for a, b in p.items() if a != 'file'}, 'method': METHOD[p['group']],
                               'filter': 'linear'} for p in v] for k, v in files.items()}}
    with open(os.path.join(PACK, 'manifest.json'), 'w') as f:
        json.dump(manifest, f, indent=0)


def read_frame(data, i):
    """The picture of frame i of a .hdp file: rgb, alpha, matte, shade (None: absent)."""
    o, n = struct.unpack_from('<QI', data, 12 + 12 * i)
    if o == 0:
        return None
    w, h, flags, strips = struct.unpack_from('<4I', data, o)
    p = o + 16
    parts, planes = [], []
    for _ in range(strips):
        n = struct.unpack_from('<I', data, p)[0]
        parts.append(np.array(Image.open(io.BytesIO(data[p + 4:p + 4 + n])).convert('RGB')))
        p += 4 + n
    for _ in range((1 if flags & 1 else 0) + (2 if flags & 2 else 0)):
        n = struct.unpack_from('<I', data, p)[0]
        planes.append(np.frombuffer(zlib.decompress(data[p + 4:p + 4 + n]), np.uint8).reshape(h, w))
        p += 4 + n
    alpha = planes.pop(0) if flags & 1 else None
    matte, shade = planes if flags & 2 else (None, None)
    return np.vstack(parts), alpha, matte, shade


def check_blast(key, plan, pal, table, data):
    """An explosion: every moment there, around its place, the light where the original has it."""
    bad = []
    version, count = struct.unpack_from('<2I', data, 4)
    if (version, count) != (2, len(plan) * blasts.MOMENTS):
        return [f'{key}: version {version}, {count} pictures for {len(plan)} frames']
    for i, (p, lo) in enumerate(zip(plan, table)):
        for step in range(blasts.MOMENTS):
            what = f'{key} {i}+{step}'
            o, n = struct.unpack_from('<QI', data, 12 + 12 * (i + step * len(plan)))
            if p['group'] == 'empty' or o == 0:
                if (p['group'] == 'empty') != (o == 0):
                    bad.append(f'{what}: missing or too many')
                continue
            flags, pic = blasts.decode(data[o:o + n])
            h, w = pic.shape[:2]
            mx, my = w - p['w'] * K, h - p['h'] * K
            if flags != blasts.LIGHT or min(mx, my) < 0 or mx % 2 or my % 2 or max(w, h) > 2048:
                bad.append(f'{what}: {w}x{h} for {p["w"]}x{p["h"]}')
                continue
            if step or (lo >= 0).sum() < 150:
                continue
            part = pic[my // 2:h - my // 2, mx // 2:w - mx // 2].reshape(p['h'], K, p['w'], K, 3).mean((1, 3))
            want = pal[lo.clip(0)] * (lo >= 0)[..., None]
            a, b = (blur(np.pad(x.astype(float), ((8, 8), (8, 8), (0, 0))), 4) for x in (part, want))
            like = np.corrcoef(a.max(2).ravel(), b.max(2).ravel())[0, 1]
            hue = np.abs(a.sum((0, 1)) / a.sum() - b.sum((0, 1)) / b.sum()).max()
            gain = a.sum() / b.sum()
            # The flames and the glow change them a little, and the sparks outshine a small frame.
            if like < .6 or (hue > .3 and (lo >= 0).sum() > 800) or not .7 < gain < 5:
                bad.append(f'{what}: likeness {like:.2f}, hue off by {hue:.2f}, light {gain:.2f}')
    return bad


# A glow is added, so there may be more light than in the original: how alike, how far off in hue, how much light.
LIKE = {'sun': (.90, .12, (.6, 1.9)), 'galaxy': (.72, .16, (.5, 4)), 'bolt': (.80, .22, (.5, 4)), 'star': (.80, .25, (.4, 6))}


def check_light(what, p, pal, lo, blob):
    """A picture of light: around its place, where the original has it, in its colours."""
    flags, pic = blasts.decode(blob)
    h, w = pic.shape[:2]
    mx, my = w - p['w'] * K, h - p['h'] * K
    if flags != (blasts.LIGHT | (lights.SOLID if p['group'] == 'sun' and lights.SUNS[p['frame']][0] else 0)):
        return [f'{what}: flags {flags}']
    if min(mx, my) < 0 or mx % 2 or my % 2 or max(w, h) > 2048:
        return [f'{what}: {w}x{h} for {p["w"]}x{p["h"]}']
    part = pic[my // 2:h - my // 2, mx // 2:w - mx // 2].reshape(p['h'], K, p['w'], K, 3).mean((1, 3))
    want = pal[lo.clip(0)] * (lo >= 0)[..., None]
    a, b = (blur(np.pad(x.astype(float), ((8, 8), (8, 8), (0, 0))), 2) for x in (part, want))
    like = np.corrcoef(a.max(2).ravel(), b.max(2).ravel())[0, 1]
    hue = np.abs(a.sum((0, 1)) / a.sum() - b.sum((0, 1)) / b.sum()).max()
    gain = a.sum() / b.sum()
    low, far, (least, most) = LIKE[p['group']]
    if like < low or hue > far or not least < gain < most:
        return [f'{what} ({p["group"]}): likeness {like:.2f}, hue off by {hue:.2f}, light {gain:.2f}']
    return []


def check_file(job):
    key, plan, pal, table = job
    bad = []
    path = os.path.join(PACK, 'frames', key + '.hdp')
    if not os.path.exists(path):
        return [f'{key}: no file'] if any(p['group'] not in ('empty', 'unused') for p in plan) else []
    with open(path, 'rb') as f:
        data = f.read()
    if key in blasts.FILES:
        return check_blast(key, plan, pal, table, data)
    if struct.unpack_from('<I', data, 8)[0] != len(plan):
        return [f'{key}: {struct.unpack_from("<I", data, 8)[0]} frames for {len(plan)}']
    for p, lo in zip(plan, table):
        if p['group'] in ('empty', 'unused'):
            continue
        what = f"{key} {p['frame']}"
        o, n = struct.unpack_from('<QI', data, 12 + 12 * p['frame'])
        if p['group'] in LIKE and not (p['group'] == 'star' and p['frame'] == 52) and o:
            bad += check_light(what, p, pal, lo, data[o:o + n])
            continue
        got = read_frame(data, p['frame'])
        if got is None:
            if p['group'] != 'star' or pal[lo[lo >= 0]].max() > 0:
                bad.append(f'{what}: missing')
            continue
        rgb, alpha, matte, shade = got
        if rgb.shape[:2] != (p['h'] * K, p['w'] * K):
            bad.append(f'{what}: {rgb.shape[1]}x{rgb.shape[0]} for {p["w"]}x{p["h"]}')
            continue
        on = lo >= 0
        a = np.full(rgb.shape[:2], 255.) if alpha is None else alpha.astype(float)
        if matte is not None:
            s = shade / 85.
            k = np.minimum(s.astype(int), 2)
            ramp = pal[16 + k] + (pal[17 + k] - pal[16 + k]) * (s - k)[..., None]
            rgb = rgb + (ramp - rgb) * (matte / 255.)[..., None]
        box = lambda x: x.reshape(p['h'], K, p['w'], K, -1).mean((1, 3))
        a1 = box(a)[..., 0] / 255
        c1 = box(rgb * (a / 255)[..., None]) / np.maximum(a1, 1e-3)[..., None]
        want = pal[lo.clip(0)].astype(float)
        # Shape: the covered area, and its middle, as the original's.
        area = a1.sum() / on.sum()
        yy, xx = np.mgrid[0:p['h'], 0:p['w']]
        shift = np.hypot((a1 * xx).sum() / a1.sum() - xx[on].mean(), (a1 * yy).sum() / a1.sum() - yy[on].mean()) \
            if a1.sum() else 99
        drawn = p['group'] == 'pointer'  # a few pixels of outline: a smooth one covers them differently
        tiny = p['group'] in ('star', 'icon') or on.sum() < 60 or on.mean() < .03
        if not (.4 if tiny else .85) < area < (2.2 if tiny else 1.15) or shift > (1.5 if tiny else 1.2 if drawn else .6):
            bad.append(f'{what} ({p["group"]}): area {area:.2f}, shift {shift:.2f}')
        # Colour: the mean of the picture, and of its blocks.
        both = on & (a1 > .5)
        if both.any() and p['group'] != 'star':
            mean = np.abs(c1[both].mean(0) - want[both].mean(0)).max()
            local = np.abs(blur(np.where(both[..., None], c1 - want, 0), 2)).mean()
            if mean > (25 if drawn else 14) or local > 14:
                bad.append(f'{what} ({p["group"]}): colour off by {mean:.0f}, locally {local:.0f}')
    return bad


def check():
    files = read_plan()
    _, pal, logo_pal, frames = load_game()
    missing = [k for k in frames if k not in files or len(files[k]) != len(frames[k])]
    jobs = [(k, v, logo_pal if k == 'logo_gif' else pal, [None if f is None else f[2] for f in frames[k]])
            for k, v in files.items()]
    bad = [f'{k}: not in the plan' for k in missing]
    with ProcessPoolExecutor(6) as ex:
        for b in ex.map(check_file, jobs):
            bad += b
    count = {}
    for v in files.values():
        for p in v:
            count[p['group']] = count.get(p['group'], 0) + 1
    print('frames', sum(count.values()), count)
    print('problems', len(bad))
    for b in bad[:60]:
        print(' ', b)
    return 1 if bad else 0


if __name__ == '__main__':
    what, rest = sys.argv[1], sys.argv[2:]
    if what == 'extract':
        extract(rest)
    elif what == 'upscale':
        upscale((CLEAN,) if rest[:1] == ['clean'] else (CLEAN, PHOTO), [r for r in rest if r != 'clean'])
    elif what == 'pack':
        pack(rest)
    elif what == 'check':
        sys.exit(check())
