"""The game's pointers, drawn anew after the original's pixels: clean lines with a dark border, seen over anything.

The network bent them: they are a few pixels of hard outline. Lengths are in the original's pixels.
"""
import numpy as np

K = 4    # the pack's pixels for one of the original's
S = 4    # samples for one of the pack's
DARK = (8, 14, 18)
FRAMES = {('mouse_shp', n) for n in (0, 1, 2, 3, 8, 9, 10, 11)} | {('cos_star_shp', n) for n in (53, 54)}


class Canvas:
    def __init__(self, w, h):
        self.y, self.x = (np.mgrid[0:h * K * S, 0:w * K * S] + .5) / (K * S)
        self.rgb = np.zeros(self.x.shape + (3,))  # times the opacity
        self.a = np.zeros(self.x.shape)

    def lay(self, distance, colour, strength=1.):
        """What lies within `distance` < 0, over what is there."""
        a = np.clip(.5 - distance * K * S, 0, 1) * strength
        self.rgb = self.rgb * (1 - a[..., None]) + np.asarray(colour, float) * a[..., None]
        self.a = self.a * (1 - a) + a

    def result(self):
        """(rgb, opacity) of the pack's size."""
        h, w = self.a.shape
        small = lambda v: v.reshape(h // S, S, w // S, S, -1).mean((1, 3))
        a = small(self.a[..., None])
        return small(self.rgb) / np.maximum(a, 1e-4), a[..., 0] * 255


def line(x, y, ends):
    """The distance to the line through the points `ends`."""
    d = np.full(x.shape, 1e9)
    for (ax, ay), (bx, by) in zip(ends, ends[1:]):
        ux, uy = bx - ax, by - ay
        t = np.clip(((x - ax) * ux + (y - ay) * uy) / max(ux * ux + uy * uy, 1e-9), 0, 1)
        d = np.minimum(d, np.hypot(x - ax - t * ux, y - ay - t * uy))
    return d


def polygon(x, y, corners):
    """The distance to the outline of `corners`, negative inside."""
    inside = np.zeros(x.shape, bool)
    for (ax, ay), (bx, by) in zip(corners, corners[1:] + corners[:1]):
        if ay != by:
            inside ^= ((ay > y) != (by > y)) & (x < (bx - ax) * (y - ay) / (by - ay) + ax)
    return np.where(inside, -1, 1) * line(x, y, corners + corners[:1])


def blend(stops, t):
    """Colours between `stops`, [(t, colour)..]."""
    at = [s[0] for s in stops]
    return np.stack([np.interp(t, at, [s[1][k] for s in stops]) for k in range(3)], -1)


def arrow(c):
    d = polygon(c.x, c.y, [(1, .8), (10.4, 10.05), (7.75, 10.05), (9.8, 14.9), (7.1, 14.9), (5.05, 10.05), (1, 10.05)])
    c.lay(d - .95, (0, 0, 0))
    c.lay(d, blend([(0, (150, 150, 150)), (.9, (235, 235, 235)), (1.8, (255, 255, 255))], -d))


def help_arrow(c):
    arrow(c)
    bowl = [(23.5, 15.5), (24.9, 15.5)] + [(24.9 + 1.5 * np.sin(a), 17 - 1.5 * np.cos(a)) for a in np.linspace(0, np.pi, 24)] + \
        [(23.5, 18.5)]
    strokes = [[(8.5, 15.5), (8.5, 21.5)], [(11.5, 15.5), (11.5, 21.5)], [(8.5, 18.5), (11.5, 18.5)],
               [(16.4, 15.5), (13.5, 15.5), (13.5, 21.5), (16.4, 21.5)], [(13.5, 18.5), (15.7, 18.5)],
               [(18.5, 15.5), (18.5, 21.5), (21.4, 21.5)], [(23.5, 15.5), (23.5, 21.5)], bowl]
    d = np.min([line(c.x, c.y, s) for s in strokes], 0)
    c.lay(d - 1.35, (0, 0, 0))
    c.lay(d - .55, (255, 255, 255))


def ring(c, colours, dark, arms=None, reach=(0, 6.6), inner=None):
    """A ring of radius 8 about the middle, lit from outside inward by `colours`; `arms`: the colours of a cross."""
    r = np.hypot(c.x - 8.5, c.y - 8.5)
    if arms:
        u, v = np.abs(c.x - 8.5), np.abs(c.y - 8.5)
        d = np.maximum(np.minimum(u, v) - .42, np.maximum(reach[0] - r, r - reach[1]))
        c.lay(d - .5, dark, .55)
        if inner:
            c.lay(np.abs(r - 2.7) - 1.05, dark, .8)
            c.lay(np.abs(r - 2.7) - .55, inner)
        c.lay(d, blend(arms, r))
    c.lay(np.abs(r - 7.2) - 1.3, dark)
    c.lay(np.abs(r - 7.4) - .85, blend(colours, r))


def corners(c, tips):
    """Lines from the corners towards the middle, with heads if `tips`."""
    x, y = np.minimum(c.x, 17 - c.x), np.minimum(c.y, 17 - c.y)
    d = line(x, y, [(.45, .45), (5.9, 5.9) if tips else (5.35, 5.35)])
    if tips:
        d = np.minimum(d, line(x, y, [(3.5, 6.45), (6.45, 6.45), (6.45, 3.5)]))
        d = np.minimum(d, polygon(x, y, [(4.9, 6.45), (6.45, 6.45), (6.45, 4.9)]) + .5)
    c.lay(d - 1.3, (0, 0, 0))
    c.lay(d - .5, (255, 255, 255))


GREEN = [(6.5, (16, 133, 72)), (7.3, (30, 170, 40)), (8, (60, 210, 24))]
LIME = [(6.5, (44, 194, 12)), (7.3, (140, 232, 10)), (8, (215, 255, 20))]
BLUE = [(6.5, (90, 135, 190)), (7.3, (125, 186, 232)), (8, (165, 222, 255))]
DEEP = [(0, (12, 36, 48)), (3, (16, 110, 84)), (6.5, (44, 194, 30))]
ICE = [(.5, (0, 60, 110)), (3, (36, 150, 205)), (6, (115, 222, 255))]
RED = [(0, (150, 34, 62)), (1.5, (225, 62, 52)), (6.6, (225, 62, 52))]


def draw(file, number, w, h):
    """(rgb, opacity 0..255) of a frame of `FRAMES`, `w` x `h` of the original's pixels."""
    c = Canvas(w, h)
    if file == 'cos_star_shp':
        ring(c, *((GREEN, DARK, DEEP) if number == 53 else (LIME, (10, 50, 36), ICE)), reach=(.7, 6.6))
    elif number == 0:
        arrow(c)
    elif number == 1:
        help_arrow(c)
    elif number == 2:
        ring(c, GREEN, DARK, DEEP, reach=(3.6, 6.6))
    elif number == 3:
        ring(c, LIME, (10, 50, 36), ICE, reach=(.7, 6.6))
    elif number in (8, 9):
        corners(c, number == 9)
    elif number == 10:
        ring(c, BLUE, (14, 30, 58))
    else:
        ring(c, BLUE, (14, 30, 58), RED, inner=(125, 186, 232))
    return c.result()
