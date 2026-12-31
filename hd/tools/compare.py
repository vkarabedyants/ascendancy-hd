"""Compares every HD screenshot of the tour with the original 640x480 frame: compare.py <folder> [names...]

The HD frame, reduced to the original's size, must look like it: the same things in the same places and colours.
Prints per screen the mean difference and the worst place; writes a picture of the worst places.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw
from concurrent.futures import ProcessPoolExecutor

HD = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HD, 'tools'))
from make_pack import blur  # noqa: E402


def one(job):
    folder, name = job
    a = np.array(Image.open(f'{folder}/{name}.my.bmp').convert('RGB')).astype(float)
    big = Image.open(f'{folder}/{name}.my.bmp.hd.bmp').convert('RGB')
    b = np.array(big.resize((640, 480), Image.BOX)).astype(float)
    d = blur(np.abs(blur(a, 2) - blur(b, 2)).max(2), 4)
    y, x = np.unravel_index(d.argmax(), d.shape)
    box = (max(0, min(x - 40, 560)), max(0, min(y - 30, 420)))
    lo = Image.fromarray(a.astype(np.uint8)).crop((*box, box[0] + 80, box[1] + 60)).resize((320, 240), Image.NEAREST)
    hi = big.crop((box[0] * 4, box[1] * 4, box[0] * 4 + 320, box[1] * 4 + 240))
    pic = Image.new('RGB', (644, 256))
    pic.paste(lo, (0, 16))
    pic.paste(hi, (324, 16))
    ImageDraw.Draw(pic).text((2, 2), f'{name} {d.max():.0f} at {x},{y}', (255, 255, 0))
    return name, d.mean(), d.max(), (int(x), int(y)), pic


if __name__ == '__main__':
    folder = sys.argv[1]
    names = sys.argv[2:] or sorted(n[:-14] for n in os.listdir(folder) if n.endswith('.my.bmp.hd.bmp'))
    with ProcessPoolExecutor(5) as ex:
        rows = sorted(ex.map(one, [(folder, n) for n in names]), key=lambda r: -r[2])
    for n, mean, worst, at, _ in rows:
        print(f'{n:16} mean {mean:5.2f}  worst {worst:5.1f} at {at}')
    top = rows[:14]
    s = Image.new('RGB', (644 * 2, 256 * ((len(top) + 1) // 2)))
    for i, r in enumerate(top):
        s.paste(r[4], (i % 2 * 644, i // 2 * 256))
    s.save(os.path.join(folder, '_worst.png'))
