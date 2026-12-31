"""Prints the files of the pack whose pictures are all upscaled."""
import json, os
W = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'work')
have = {m: set(os.listdir(os.path.join(W, 'up', m))) for m in os.listdir(os.path.join(W, 'up'))}
want = {m: os.listdir(os.path.join(W, 'in', m)) for m in os.listdir(os.path.join(W, 'in'))}
files, bad = {p['file'] for p in json.load(open(os.path.join(W, 'plan.json')))}, set()
for m, names in want.items():
    bad |= {n.split('__')[0] for n in names if n not in have.get(m, ())}
print(' '.join(sorted(files - bad)))
