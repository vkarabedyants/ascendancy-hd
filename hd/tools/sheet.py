"""Puts screenshots side by side for viewing: sheet.py <out.png> <width of one> <columns> <bmp...>"""
import sys
from PIL import Image
out, w, cols, names = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4:]
ims = [Image.open(n).convert('RGB') for n in names]
ims = [i.resize((w, w * i.height // i.width), Image.LANCZOS if i.width > w else Image.NEAREST) for i in ims]
h = max(i.height for i in ims)
s = Image.new('RGB', (cols * w, (len(ims) + cols - 1) // cols * h))
for k, i in enumerate(ims):
    s.paste(i, (k % cols * w, k // cols * h))
s.save(out)
