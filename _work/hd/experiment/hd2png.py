import numpy as np
from PIL import Image
for n in('menu','new','map'):
    a=np.fromfile(f'shots/hd-{n}.bmp.hd',dtype=np.uint8).reshape(1920,2560,4)[...,2::-1];im=Image.fromarray(a.copy());im.save(f'shots/hd-{n}.png');im.resize((1280,960),Image.LANCZOS).save(f'shots/hd-{n}-half.png')
    Image.open(f'shots/up-{n}.bmp').convert('RGB').save(f'shots/up-{n}.png')
