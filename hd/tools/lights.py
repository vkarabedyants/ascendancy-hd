"""What shines, drawn anew as light: the suns, the galaxies of the backdrop, the shots, the stars of the map.

The network enlarges these badly: it turns the dithering into veins, flakes and dots, and keeps the hard outline that
the original needed. Here the original gives the shape and the broad colours; the surface of a sun, its corona, the dust
and the small stars of a galaxy and the glow around a shot are drawn.

Stored like the explosions (`blasts.py`): light on black, possibly larger than the original's frame. A sun also has a
body, which hides what is behind it.
"""
import zlib

import numpy as np
from PIL import Image

import blasts
from blasts import K, noise, sample, soft, to_light, to_picture

SOLID = 1  # the frame flag: the opacity of the body follows

# frame: radius of the disc (part of the frame's size), grain (how strong, how large), flames on the rim, corona (strength, width)
SUNS = {
    0: (.415, .50, 1.1, 1.0, 1.1, .070),   # blue giant
    1: (.420, .45, 1.1, 1.0, 1.1, .070),   # pink-red giant
    2: (.430, .55, .9, .8, 1.2, .070),     # red giant
    3: (.400, .55, 1.1, 1.1, 1.2, .080),   # orange giant
    4: (.362, .28, 1.4, .30, 1.0, .130),
    5: (.362, .28, 1.4, .30, .9, .130),
    6: (.370, .48, 1.1, .6, 1.0, .120),
    7: (.362, .32, 1.1, .35, 1.0, .130),
    8: (.395, .50, 1.2, .5, 1.1, .120),
    9: (.420, .45, 1.1, .7, 1.1, .070),
    10: (.262, .25, 1.0, .25, 1.3, .300),  # blue dwarf: a small disc in a wide shine
    11: (0, .0, 1.0, .0, 1.0, .0),         # no disc: a cloud of light
    12: (.425, .28, 1.2, .5, 1.1, .070),   # red dwarf with a white heart
}
# Shots of fire, plasma and sparks; the others are things.
BOLTS = ('bullet00_shp', 'bullet01_shp', 'bullet02_shp', 'bullet03_shp', 'bullet04_shp', 'bullet05_shp', 'bullet06_shp', 'bullet08_shp',
         'bullet09_shp', 'orbb00_shp', 'orbb01_shp', 'orbb02_shp', 'sg32bull_shp', 'sg35bull_shp', 'sg37bull_shp', 'sg45bull_shp',
         'sg47bull_shp', 'sg49bull_shp', 'sg50bull_shp', 'sg61bull_shp', 'sg66bull_shp', 'sg68bull_shp', 'sg70bull_shp')
GROUPS = {'lanes_shp': 'ball', 'suns_shp': 'sun', 'nebulae_shp': 'galaxy', **{k: 'bolt' for k in BOLTS}}


def smooth_up(a, size):
    planes = [np.array(Image.fromarray(a[..., k].astype(np.float32)).resize(size, Image.BICUBIC)) for k in range(a.shape[2])]
    return np.dstack(planes)


def trimmed(light, mx, my, solid=None):
    """Light to a picture, its empty border cut off evenly: (margin x, margin y, picture on black, solid)."""
    rgb = to_picture(light)
    lit = rgb.max(2) >= 2
    ys, xs = np.nonzero(lit.any(1))[0], np.nonzero(lit.any(0))[0]
    h, w = lit.shape
    if len(ys):
        cy, cx = min(ys[0], h - 1 - ys[-1], my), min(xs[0], w - 1 - xs[-1], mx)
    else:
        cy, cx = my, mx
    part = (slice(cy, h - cy), slice(cx, w - cx))
    return mx - cx, my - cy, rgb[part], None if solid is None else solid[part]


def sun(number, lo, on):
    """`lo`: the original's frame (float rgb), `on`: its opaque pixels."""
    radius, grain, size, flames, shine, wide = SUNS[number]
    h, w = on.shape
    radius *= max(h, w)
    seed = zlib.crc32(b'sun%d' % number)
    dark = lo * on[..., None]
    # The lists of planets and ships cut it at the original's frame: little reaches beyond. The light farther out is the
    # engine's (`vfx_shine`).
    m = 24
    H, W = h * K + 2 * m, w * K + 2 * m
    if not radius:
        light = to_light(smooth_up(blasts.blur(dark.astype(np.float32), 1), (w * K, h * K)).clip(0, 255))
        light = np.pad(light, ((m, m), (m, m), (0, 0)))
        light = .75 * soft(light, 3) + .25 * light
        n = noise(seed, 1.5, 1024, 4)[:H, :W]
        level = np.clip(light.max(2) / .3, 0, 1)
        light = light * np.exp(.42 * n * level)[..., None]
        light = light + .25 * soft(light, 12) + .16 * soft(light, 40)
        return trimmed(light * round_end((H, W), m), m, m)
    # The middle of the disc is that of the frame's bright pixels.
    v = on.astype(float)
    cy, cx = [(v * g).sum() / v.sum() for g in np.mgrid[0:h, 0:w]]
    R = radius * K
    ys, xs = np.mgrid[0:H, 0:W].astype(np.float32)
    dy, dx = ys - (m + (cy + .5) * K - .5), xs - (m + (cx + .5) * K - .5)
    d = np.hypot(dy, dx)
    # Broad colours of the surface, without the dithering: beyond the disc they go on from its rim.
    yy, xx = np.mgrid[0:h, 0:w]
    inside = (np.hypot(yy - cy, xx - cx) < radius - 1.5) & on
    weight = inside.astype(np.float32)[..., None]
    for s in (2.4, 6, 18):  # finer where there is something, wider where not
        a, b = soft(dark.astype(np.float32) * inside[..., None], s), soft(weight, s)
        part = a / np.maximum(b, 1e-3)
        broad = part if s == 2.4 else np.where(known, broad, part)
        known = (b > .05) if s == 2.4 else known | (b > .05)
    broad = np.pad(broad, ((m // K, m // K), (m // K, m // K), (0, 0)), mode='edge')
    body = to_light(smooth_up(broad, (W, H)).clip(0, 255))
    # Noise on the ball: its points turn away from us towards the rim.
    q = (d / R).clip(0, .999)
    stretch = np.arcsin(q) / np.maximum(q, 1e-3) / R
    u, t = dy * stretch, dx * stretch
    s = 95 / size
    warp = [noise(seed + k, 1.7) for k in range(2)]
    wy, wx = (sample(n, u * s * .8 + 9, t * s * .8 + 40, True) * 7 for n in warp)
    cells = noise(seed + 5, 1.45, 512, 9)
    veins = sample(cells, u * s * 1.5 + wy, t * s * 1.5 + wx, True)
    fine = sample(noise(seed + 6, .9, 512, 14), u * s * 2.6 + wy, t * s * 2.6 + wx, True)
    veins = (1.05 - 1.35 * np.abs(veins)) * .85 + .13 * fine  # bright threads between the cells
    body = body * np.exp(grain * veins)[..., None]
    # The hot parts go on to the next colour, and only then to white.
    body = body + np.maximum(body.max(2) - 2.2, 0)[..., None] * np.array([.03, .20, .03], np.float32)
    # The rim shines through the thin gas in front of it.
    rim = np.exp(-((1 - q) / .045)) * .9 + np.exp(-((1 - q) / .16)) * .35
    ring = (np.abs(np.hypot(yy - cy, xx - cx) - radius) < radius * .12) & on
    halo, own = to_light(dark[ring].mean(0)), to_light(dark[inside].mean(0))
    halo = .55 * halo / halo.max() + .45 * own / own.max()
    halo = halo / halo.max()
    body = body * (.80 + .30 * q[..., None] ** 2) + (rim * shine * .55)[..., None] * halo
    solid = np.clip((R + 1.2 - d) / 2.4, 0, 1)
    # The corona: a glow, rays, and tongues of fire on the rim.
    far = np.maximum(d - R, 0) / R
    angle = np.arctan2(dy, dx)
    turn = angle / (2 * np.pi) * 512
    rays = sample(noise(seed + 20, 1.2, 512, 5), turn * 1. + 3 * wy * .1, far * 60 + 20, True)
    flare = sample(noise(seed + 21, 1.25, 512, 6), turn * 2 + 26 * far + wx * .3, far * 210, True)
    glow = np.exp(-far / wide) * .75 + np.exp(-far / (wide * 2.6)) * .10
    glow = glow * np.exp((.22 + .25 * flames) * rays * np.clip(far / .05, 0, 1))
    tongues = flames * np.exp(-far / .05) * np.maximum(1.1 - 1.5 * np.abs(flare), 0) ** 1.6 * 1.6
    out = (glow * shine + tongues)[..., None] * halo
    light = body * solid[..., None] + out * (1 - solid)[..., None]
    light = light + .05 * soft(body * solid[..., None], R * .12) * shine
    # Round, and nothing at the border of the picture.
    last = min(H, W) / 2 - 2
    fade = np.clip((last - d) / max(last - R, 1), 0, 1)
    light = light * np.maximum(fade * fade * (3 - 2 * fade), solid)[..., None]
    return trimmed(light, m, m, solid)


def small_stars(light, seed, count, low=.25, high=1.6):
    """Single stars, more of them where there is more light."""
    rng = np.random.default_rng(seed + 77)
    h, w = light.shape[:2]
    level = light.max(2).clip(0) ** .6
    if level.sum() <= 0:
        return np.zeros_like(light)
    at = np.searchsorted(np.cumsum(level.ravel() / level.sum()), rng.random(count)).clip(0, h * w - 1)
    out = np.zeros_like(light)
    for p, power, size, white in zip(at, rng.pareto(2.2, count), rng.uniform(.55, .95, count), rng.uniform(.3, .9, count)):
        y, x = divmod(int(p), w)
        y0, x0 = max(0, y - 4), max(0, x - 4)
        ys, xs = np.mgrid[y0:min(h, y + 5), x0:min(w, x + 5)]
        fy, fx = y + rng.uniform(-.5, .5), x + rng.uniform(-.5, .5)
        g = np.exp(-((ys - fy) ** 2 + (xs - fx) ** 2) / (2 * size * size))
        own = light[y, x] / max(light[y, x].max(), 1e-4)
        out[y0:y0 + g.shape[0], x0:x0 + g.shape[1]] += g[..., None] * (own * (1 - white) + white) * min(low * (1 + power), high)
    return out


def lone_pixels(lo, on):
    """The original's single bright pixels: its stars."""
    h, w = on.shape
    v = lo.max(2) * on
    p = np.pad(v, 1)
    around = np.stack([p[1 + dy:h + 1 + dy, 1 + dx:w + 1 + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx])
    return (v > 95) & (v > 1.5 * around.max(0))


def galaxy(number, lo, on, big):
    """`big`: the network's enlargement of the frame on black, without its dithering."""
    h, w = on.shape
    seed = zlib.crc32(b'galaxy%d' % number)
    m = 64
    light = np.pad(to_light(big), ((m, m), (m, m), (0, 0)))
    H, W = light.shape[:2]
    stars = lone_pixels(lo, on)
    # The dust is smooth; what the network made of it keeps a part of its shape.
    own = {6: .30, 7: .50, 8: .40}.get(number, .15)  # the galaxies with arms: more of it
    dust = (1 - own) * (.65 * soft(light, 5.5) + .35 * soft(light, 2.2)) + own * soft(light, 1)
    n = .6 * noise(seed, 1.6, 512, 5)[:H, :W] + .5 * noise(seed + 1, 1.1, 512, 12)[:H, :W]
    dust = dust * np.exp(.5 * n * np.clip(dust.max(2) / .05, 0, 1))[..., None]
    dust = dust * 1.15 + .22 * soft(dust, 9) + .12 * soft(dust, 24)
    area = float((to_picture(dust).max(2) > 20).sum())
    dust = dust + small_stars(dust, seed, int(area / 42), .10, 1.2)
    for y, x in zip(*np.nonzero(stars)):  # the original's own
        cy, cx = m + (y + .5) * K - .5, m + (x + .5) * K - .5
        ys, xs = np.mgrid[int(cy) - 9:int(cy) + 11, int(cx) - 9:int(cx) + 11]
        r2 = (ys - cy) ** 2 + (xs - cx) ** 2
        ok = (ys >= 0) & (ys < H) & (xs >= 0) & (xs < W)
        g = (np.exp(-r2 / 1.9) + .07 * np.exp(-r2 / 16)) * ok
        np.add.at(dust, (ys.clip(0, H - 1), xs.clip(0, W - 1)), (g[..., None] * to_light(lo[y, x]) * 1.2).astype(np.float32))
    return trimmed(dust * round_end((H, W), m), m, m)


def round_end(shape, m):
    """1 in the frame, falling to 0 before the border of its margin `m`, with round corners."""
    h, w = shape
    y = np.maximum(np.maximum(m - np.arange(h), np.arange(h) - (h - 1 - m)), 0)
    x = np.maximum(np.maximum(m - np.arange(w), np.arange(w) - (w - 1 - m)), 0)
    v = (1 - np.hypot(y[:, None], x[None]) / (m - 1)).clip(0, 1)
    return (v * v * (3 - 2 * v))[..., None].astype(np.float32)


def bolt(big):
    """A shot: the network's enlargement without an outline, a hot heart and a glow."""
    m = 72
    light = np.pad(to_light(big), ((m, m), (m, m), (0, 0)))
    light = .55 * light + .45 * soft(light, 2)
    light = light * (1 + .5 * np.clip(light.max(2, keepdims=True) / 1.2, 0, 1))
    light = light + .22 * soft(light, 5) + .20 * soft(light, 11) + .12 * soft(light, 22)
    return trimmed(light * round_end(light.shape[:2], m), m, m)


def map_star(lo, on):
    """A star of the map, which is up to five pixels wide: a point with a shine of its colour."""
    h, w = on.shape
    lit = lo * on[..., None]
    v = lit.max(2)
    if v.max() < 1:
        return None
    m = 24
    H, W = h * K + 2 * m, w * K + 2 * m
    cy, cx = m + h * K / 2 - .5, m + w * K / 2 - .5
    ys, xs = np.mgrid[0:H, 0:W]
    r = np.hypot(ys - cy, xs - cx)
    heart = lit.reshape(-1, 3)[v.argmax()]
    around = (lit * v[..., None]).sum((0, 1)) / v.sum()
    power = v.max() / 255.
    colour = to_light(around)
    colour = colour / max(colour.max(), 1e-4)
    wide = {1: 1.5, 3: 3.2}.get(max(h, w), 5.2)
    core = to_light(heart) * 1.25
    light = np.exp(-(r / wide) ** 2)[..., None] * core
    light = light + (np.exp(-r / (wide * 1.1)) * .55 * power ** 1.5)[..., None] * colour
    light = light + (np.exp(-r / (wide * 2.4)) * .10 * power ** 2)[..., None] * colour
    light = light * (np.clip(1 - r / (min(H, W) / 2 - 1), 0, 1) ** 1.5)[..., None]  # round to the end
    return trimmed(light.astype(np.float32), m, m)


def ball(number, lo, on, big, bare):
    """An end of a star lane: a ball of glass with mist in it, blue or red, and a beacon inside in frames 2 and 3.

    (rgb, opacity). `big` is the network's, of which the beacon is kept; `bare` the original's ball without one.
    """
    h, w = on.shape
    there = (bare.max(2) > 0)[..., None].astype(float)
    glass = soft(bare * there, 2.4) / np.maximum(soft(there, 2.4), 1e-3)  # without the dithering
    beacon = None
    if number >= 2:
        glass = np.pad(glass, ((0, max(h - glass.shape[0], 0)), (0, max(w - glass.shape[1], 0)), (0, 0)), 'edge')[:h, :w]
        beacon = (np.abs(lo - glass).max(2) > 62) & (np.hypot(*(np.mgrid[0:h, 0:w] + .5 - [[[h / 2]], [[w / 2]]])) < w * .42)
        rows = np.maximum.accumulate(beacon, 1) & np.maximum.accumulate(beacon[:, ::-1], 1)[:, ::-1]
        beacon = soft((rows & (soft(beacon[..., None].astype(float), 1.5)[..., 0] > .35))[..., None].astype(float), .6)[..., 0]
    H, W = h * K, w * K
    ys, xs = np.mgrid[0:H, 0:W]
    dy, dx = (ys - H / 2 + .5) / (H / 2), (xs - W / 2 + .5) / (W / 2)
    d = np.hypot(dy, dx)
    rgb = smooth_up(glass, (W, H)).astype(float)
    # The mist: grey in the coloured glass; threads in it, bent by the ball.
    bulge = 1 / np.sqrt(np.maximum(1.25 - d * d, .1))
    wave = noise(40 + number % 2, 1.5, low=4)
    u, v = dy * bulge * 120 + 200, dx * bulge * 120 + 200
    warp = sample(noise(50, 2.2), u, v, True) * 16
    threads = sample(wave, u + warp, v - warp, True)
    grey = np.clip(rgb.min(2) / 70., 0, 1)
    rgb *= (1 + np.clip(threads, -2, 2.5) * .20 * grey)[..., None]
    # The glass: brighter where one looks along it, a line of light at the rim.
    tint = np.array([.16, .42, 1.]) if number % 2 == 0 else np.array([1., .17, .13])
    along = np.clip((d - .72) / .28, 0, 1)
    light = .5 - .5 * dy  # from above
    rgb += (along ** 3 * (38 + 60 * light))[..., None] * tint
    rim = np.exp(-((d - .972) / .012) ** 2) * (.35 + .65 * light ** 2)
    rgb += rim[..., None] * (tint * 90 + 55)
    if beacon is not None:
        a = smooth_up(np.repeat(beacon[..., None], 3, 2) * 255, (W, H))[..., :1] / 255
        a = np.clip((a - .5) * 2.4 + .5, 0, 1)
        rgb = rgb * (1 - a) + np.asarray(big, float) * a
    return rgb.clip(0, 255), np.clip((1 - d) * W / 2 + .5, 0, 1) * 255


def encode(drawn):
    """A frame of the pack (`.hdp`) of what the functions above return."""
    _, _, rgb, solid = drawn
    data = blasts.encode(rgb)
    if solid is None:
        return data
    z = zlib.compress(solid_bytes(solid), 6)
    flags = (blasts.LIGHT | SOLID).to_bytes(4, 'little')
    return data[:8] + flags + data[12:] + len(z).to_bytes(4, 'little') + z


def solid_bytes(solid):
    return (solid * 255).round().clip(0, 255).astype(np.uint8).tobytes()
