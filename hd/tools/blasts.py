"""The battle's explosions, drawn anew as light: ten frames of the original become forty.

The original's frames, without the dithering and enlarged by the network (`make_pack.py`), give the shape, the colours
and the timing. Between two of them the blast is drawn on its way (MOMENTS pictures for each frame); flames of
moving noise, sparks and a glow around are added, and nothing has an outline any more.

A picture is stored as its light on black: the engine makes the opacity from the brightness. It may be larger than the
original's frame, by the same margin on both sides.
"""
import io
import os
import struct
import zlib

import numpy as np
from PIL import Image

K = 4
MOMENTS = 4
LIGHT = 4  # the frame flag
FULL = .96  # the light that shows as white

# file: flames (how strong), sparks (how many), glow, a wave
FIRE = {
    'destroy_shp': (1., 170, 1.1, True), 'destroy2_shp': (1., 200, 1.1, True),
    'expl00_shp': (.35, 60, 1., False), 'expl01_shp': (1., 90, 1., False), 'expl02_shp': (1., 110, 1., True),
    'expl03_shp': (1., 70, 1., False), 'expl05_shp': (1., 90, 1., False), 'expl06_shp': (.9, 110, 1., False),
    'expl07_shp': (.8, 60, .9, False), 'expl09_shp': (.5, 110, 1., False),
    'orbex00_shp': (1., 120, 1., True), 'orbex01_shp': (.9, 60, 1., False), 'orbex02_shp': (.7, 90, 1., False),
    'sg35expl_shp': (.6, 90, 1., False), 'sg37expl_shp': (.7, 90, 1., False), 'sg47expl_shp': (.9, 100, 1., False),
    'sg49expl_shp': (.4, 90, 1., False), 'sg50expl_shp': (.6, 90, 1., False), 'sg66expl_shp': (.5, 80, 1., False),
    'sg70expl_shp': (.8, 90, 1., False), 'ss53expl_shp': (1., 60, 1., False),
}
# Light without fire: stars, rings, fields.
GLOW = ('blueexit_shp', 'redexit_shp', 'expl04_shp', 'expl08_shp', 'sg33expl_shp', 'sg45expl_shp', 'sg51expl_shp', 'sg61expl_shp',
        'sg64expl_shp', 'shield_shp', 'ss57expl_shp', 'ss63expl_shp', 'ss65expl_shp', 'ss75expl_shp')
# Left as they are, being things and not light: sg34, sg48, sg54, sg62, sm38, sm72, ss69.
FILES = {**FIRE, **{k: (0., 0, .8, False) for k in GLOW}}


def blur(a, r):
    r = int(round(r))
    if r <= 0:
        return a
    n = 2 * r + 1
    p = np.pad(a, ((r + 1, r), (r + 1, r)) + ((0, 0),) * (a.ndim - 2)).astype(np.float64)
    c = p.cumsum(0).cumsum(1)
    return ((c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]) / (n * n)).astype(np.float32)


def soft(a, s):
    """Nearly a Gaussian blur of deviation `s`, wide ones on a smaller picture."""
    f = 1
    while s / f > 8 and min(a.shape[:2]) // (2 * f) > 8:
        f *= 2
    h, w = a.shape[:2]
    if f > 1:
        p = np.pad(a, ((0, -h % f), (0, -w % f), (0, 0)))
        a = p.reshape(p.shape[0] // f, f, p.shape[1] // f, f, -1).mean((1, 3))
    r = max(1, s / f)
    for _ in range(3):
        a = blur(a, r)
    if f > 1:
        a = np.dstack([np.array(Image.fromarray(a[..., k]).resize((a.shape[1] * f, a.shape[0] * f), Image.BICUBIC))
                       for k in range(a.shape[2])])[:h, :w].clip(0)
    return a


def to_light(rgb):
    return -np.log(1 - FULL * (np.clip(rgb, 0, 255) / 255.) ** 2.2).astype(np.float32)


def to_picture(light):
    return (((1 - np.exp(-light)) / FULL).clip(0, 1) ** (1 / 2.2) * 255).astype(np.float32)


def noise(seed, beta, size=512, low=3):
    """A tile of noise whose strength falls with the frequency, mean 0, deviation 1."""
    rng = np.random.default_rng(seed)
    f = np.hypot(np.fft.fftfreq(size)[:, None], np.fft.rfftfreq(size)[None]) * size
    spec = np.where(f >= low, 1 / np.maximum(f, 1) ** beta, 0)
    n = np.fft.irfft2(np.fft.rfft2(rng.normal(size=(size, size))) * spec, (size, size))
    return ((n - n.mean()) / n.std()).astype(np.float32)


def sample(a, y, x, wrap=False):
    """`a` at the points (y, x), between its pixels; outside: 0."""
    h, w = a.shape[:2]
    y0, x0 = np.floor(y).astype(np.int32), np.floor(x).astype(np.int32)
    fy, fx = (y - y0).astype(np.float32), (x - x0).astype(np.float32)
    if a.ndim == 3:
        fy, fx = fy[..., None], fx[..., None]
    if wrap:
        at = lambda j, i: a[j % h, i % w]
    else:
        p = np.pad(a, ((1, 1), (1, 1)) + ((0, 0),) * (a.ndim - 2))
        at = lambda j, i: p[(j + 1).clip(0, h + 1), (i + 1).clip(0, w + 1)]
    return (at(y0, x0) * (1 - fx) + at(y0, x0 + 1) * fx) * (1 - fy) + (at(y0 + 1, x0) * (1 - fx) + at(y0 + 1, x0 + 1) * fx) * fy


class Blast:
    """The frames of one file: `frames` are (x0, y0, picture on black enlarged K times) or None, around the hotspot."""

    def __init__(self, key, frames):
        self.key, self.frames = key, frames
        self.flames, self.sparks, self.glow, self.wave = FILES[key]
        self.light = [None if f is None else to_light(f[2]) for f in frames]
        self.middle, self.radius, self.power = [], [], []
        for f, e in zip(frames, self.light):
            if f is None or e.sum() == 0:
                self.middle.append(None), self.radius.append(None), self.power.append(0.)
                continue
            v = e.sum(2) ** .7
            ys, xs = np.mgrid[0:v.shape[0], 0:v.shape[1]]
            c = np.array([(v * ys).sum(), (v * xs).sum()]) / v.sum()
            self.radius.append(float(np.sqrt((v * ((ys - c[0]) ** 2 + (xs - c[1]) ** 2)).sum() / v.sum())))
            self.middle.append(c + np.array([f[1], f[0]]) * K)
            self.power.append(float(e.max(2).mean() * e.shape[0] * e.shape[1]))
        self.reach = max(max(abs(f[0]), abs(f[1]), abs(f[0] + f[2].shape[1] / K), abs(f[1] + f[2].shape[0] / K))
                         for f in frames if f) * K
        there = [i for i, r in enumerate(self.radius) if r is not None]
        self.first, self.last = there[0], there[-1]
        seed = zlib.crc32(key.encode())
        self.rng = np.random.default_rng(seed)
        if self.flames:
            self.big = [noise(seed + k, 1.9) for k in range(4)]
            self.fine = [noise(seed + 9 + k, 1.25, low=6) for k in range(2)]
        # The blast's own colour, for the sparks.
        e = np.concatenate([x.reshape(-1, 3) for x in self.light if x is not None])
        w = e.max(1) * (e.max(1) > .15)
        self.colour = (e * w[:, None]).sum(0) / max(w.sum(), 1e-6)
        self.colour = self.colour / max(self.colour.max(), 1e-6)
        n = self.sparks
        a = self.rng.uniform(0, 2 * np.pi, n)
        self.way = np.stack([np.sin(a), np.cos(a)], 1)
        self.speed = self.rng.uniform(.25, 1.25, n)
        self.born = self.rng.uniform(0, .3, n) ** 1.3
        self.life = self.rng.uniform(.3, .8, n)
        self.size = self.rng.uniform(.8, 1.9, n)
        self.heat = self.rng.uniform(.7, 2.6, n)

    def box(self, i):
        """The pixels a picture of frame i may cover: left, top, width, height, around the hotspot."""
        x0, y0, pic = self.frames[i]
        h, w = pic.shape[:2]
        m = int(np.ceil(self.reach * 1.45 / 16) * 16)
        return m, x0 * K, y0 * K, w, h

    def moment(self, i, part):
        """The light at `part` (0..1) of the way from frame i to the next one, in a square of 2m pixels."""
        m = self.box(i)[0]
        ys, xs = np.mgrid[-m:m, -m:m].astype(np.float32)
        nxt = i + 1 if i + 1 < len(self.frames) and self.radius[i + 1] is not None else None
        ca, ra = self.middle[i], self.radius[i]
        cb, rb = (self.middle[nxt], self.radius[nxt]) if nxt is not None else (ca, ra * 1.04)
        c, r = ca + (cb - ca) * part, ra + (rb - ra) * part
        dy, dx = ys - c[0], xs - c[1]
        time = i + part
        if self.flames:
            # Noise that grows with the blast and changes with time.
            s = 95 / max(r, self.reach * .22)
            q = (dy * s, dx * s)
            turn = time * .42
            big = [sample(n, q[0] + 31 * k, q[1] + 77 * k, True) for k, n in enumerate(self.big)]
            warp = self.flames * max(r * .085, 3.)
            wy = (big[0] * np.cos(turn) + big[1] * np.sin(turn)) * warp
            wx = (big[2] * np.cos(turn) + big[3] * np.sin(turn)) * warp
        else:
            wy = wx = 0

        def source(j, cj, rj):
            f = self.frames[j]
            k = np.clip(rj / max(r, 1e-3), .5, 2.)
            y = cj[0] + (dy + wy) * k - f[1] * K
            x = cj[1] + (dx + wx) * k - f[0] * K
            return sample(self.light[j], y, x)

        light = source(i, ca, ra) * (1 - part)
        if nxt is not None:
            light = light + source(nxt, cb, rb) * part
        if self.flames:
            f = [sample(n, (q[0] + wy * s * .8) * 1.7, (q[1] + wx * s * .8) * 1.7, True) for n in self.fine]
            n = f[0] * np.cos(turn * 1.3) + f[1] * np.sin(turn * 1.3)
            veins = 1.15 - 1.5 * np.abs(n)  # bright threads where the noise changes its sign
            level = light.max(2)
            k = self.flames * np.clip(level / .12, 0, 1)
            light = light * np.exp(k * (.75 * veins - .1))[..., None]
            # The hottest parts go on from red to yellow (from blue to cyan), and only then to white.
            order = np.argsort(np.argsort(light + np.array([0, .01, 0], np.float32), 2), 2)
            light = light + np.maximum(light.max(2) - 2.4, 0)[..., None] * np.array([.02, .16, 0], np.float32)[order]
        if self.sparks:
            light = light + self.flying(time, m)
        g = self.glow
        light = light + g * (.20 * soft(light, self.reach * .035) + .16 * soft(light, self.reach * .10) + .10 * soft(light, self.reach * .22))
        if self.wave:  # after the glow, or the ring looks like a bubble
            light = light + self.front(time, ys, xs)
        # Nothing is cut at the border of the picture.
        edge = np.clip((m - 1 - np.maximum(np.abs(ys), np.abs(xs))) / (m * .12), 0, 1)
        return light * edge[..., None]

    def flying(self, time, m):
        """The sparks: each slows down, cools and draws a short trail."""
        out = np.zeros((2 * m, 2 * m, 3), np.float32)
        span = self.last - self.first + 1
        t = (time - self.first) / span
        c = self.middle[self.first]
        for k in range(self.sparks):
            age = (t - self.born[k]) / self.life[k]
            if not 0 < age < 1:
                continue
            far = lambda a: (1 - np.exp(-2.6 * a)) / (1 - np.exp(-2.6)) * self.speed[k] * self.reach * .98
            d1, d0 = far(age), far(max(0, age - .09))
            fade = np.clip(age / .12, 0, 1) * (1 - age) ** 1.3
            heat = self.heat[k] * fade
            colour = self.colour * (1 - .5 * fade) + .5 * fade
            colour = colour * np.array([1, 1 - .35 * age, 1 - .5 * age]) if self.colour[0] >= self.colour[2] else colour
            p1, p0 = c + self.way[k] * d1 + m, c + self.way[k] * d0 + m
            s = self.size[k] * (1.25 - .5 * age)
            lo = np.floor(np.minimum(p0, p1) - 4 * s).astype(int).clip(0, 2 * m)
            hi = np.ceil(np.maximum(p0, p1) + 4 * s).astype(int).clip(0, 2 * m)
            if (hi <= lo).any():
                continue
            y, x = np.mgrid[lo[0]:hi[0], lo[1]:hi[1]]
            v = p1 - p0
            u = (((y - p0[0]) * v[0] + (x - p0[1]) * v[1]) / max(v @ v, 1e-6)).clip(0, 1)
            d = (y - p0[0] - u * v[0]) ** 2 + (x - p0[1] - u * v[1]) ** 2
            out[lo[0]:hi[0], lo[1]:hi[1]] += (np.exp(-d / (2 * s * s)) * (.12 + .88 * u ** 2) * heat)[..., None] * colour
        return out

    def front(self, time, ys, xs):
        """A thin ring of light that outruns the blast."""
        t = (time - self.first) / (self.last - self.first + 1)
        c = self.middle[self.first]
        r = self.reach * 1.25 * (1 - np.exp(-3.2 * t)) / (1 - np.exp(-3.2))
        d = np.hypot(ys - c[0], xs - c[1]) - r
        wide = 2 + 6 * t
        ring = np.where(d > 0, np.exp(-(d / wide) ** 2), np.exp(d / (wide * 2.2)))
        return (ring * .22 * np.clip(t / .06, 0, 1) * max(0, 1 - 1.5 * t) ** 1.5)[..., None] * (self.colour * .7 + .3)

    def picture(self, i, step):
        """(margin x, margin y, picture on black) of frame i at moment `step`."""
        m, left, top, w, h = self.box(i)
        rgb = to_picture(self.moment(i, step / MOMENTS))
        lit = rgb.max(2) >= 2
        if not lit.any():
            lit[m, m] = True
        ys, xs = np.nonzero(lit.any(1))[0], np.nonzero(lit.any(0))[0]
        # The same margin on both sides of the original's frame.
        mx = max(0, left - (xs[0] - m), (xs[-1] + 1 - m) - (left + w))
        my = max(0, top - (ys[0] - m), (ys[-1] + 1 - m) - (top + h))
        out = np.zeros((h + 2 * my, w + 2 * mx, 3), np.float32)
        y0, x0 = top - my + m, left - mx + m
        a, b = max(0, y0), max(0, x0)
        part = rgb[a:y0 + out.shape[0], b:x0 + out.shape[1]]
        out[a - y0:a - y0 + part.shape[0], b - x0:b - x0 + part.shape[1]] = part
        return mx, my, out


def encode(rgb):
    """In strips, which the engine unpacks at the same time: a picture has to be there in a few milliseconds."""
    h, w = rgb.shape[:2]
    rgb = rgb.clip(0, 255).round().astype(np.uint8)
    strips = int(np.clip(w * h // 60_000, 1, 10))
    rows = (h + strips - 1) // strips
    strips = (h + rows - 1) // rows
    out = [struct.pack('<4I', w, h, LIGHT, strips)]
    for s in range(strips):
        b = io.BytesIO()
        Image.fromarray(rgb[s * rows:(s + 1) * rows]).save(b, 'JPEG', quality=93, subsampling=0)
        out += [struct.pack('<I', b.tell()), b.getvalue()]
    return b''.join(out)


def decode(data):
    """The picture of `encode`: its flags, and the light on black."""
    w, h, flags, strips = struct.unpack_from('<4I', data)
    at, parts = 16, []
    for _ in range(strips):
        n = struct.unpack_from('<I', data, at)[0]
        parts.append(np.array(Image.open(io.BytesIO(data[at + 4:at + 4 + n])).convert('RGB')))
        at += 4 + n
    pic = np.vstack(parts).astype(np.float32)
    if pic.shape[:2] != (h, w):
        raise ValueError('strips of another picture')
    return flags, pic
