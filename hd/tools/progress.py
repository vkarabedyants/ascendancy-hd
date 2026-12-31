"""How much of the pictures is upscaled, by area."""
import os
from PIL import Image
W = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'work')
for m in sorted(os.listdir(os.path.join(W, 'in'))):
    a = b = 0
    done = set(os.listdir(os.path.join(W, 'up', m))) if os.path.isdir(os.path.join(W, 'up', m)) else set()
    for n in os.listdir(os.path.join(W, 'in', m)):
        w, h = Image.open(os.path.join(W, 'in', m, n)).size
        b += w * h
        a += w * h * (n in done)
    print(m, f'{a / 1e6:.1f} of {b / 1e6:.1f} Mpx')
