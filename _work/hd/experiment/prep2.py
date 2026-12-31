import glob,os,sys
import numpy as np
from PIL import Image,ImageFilter
for f in glob.glob('hd/lo/*.png'):
    im=Image.open(f).convert('RGBA');a=np.array(im);rgb=a[...,:3].astype(float);k=a[...,3]>0
    for _ in range(12):
        if k.all():break
        p=np.pad(rgb*k[...,None],((1,1),(1,1),(0,0)));q=np.pad(k.astype(float),1);s=0;n=0
        for dy in(-1,0,1):
            for dx in(-1,0,1):
                s=s+p[1+dy:p.shape[0]-1+dy,1+dx:p.shape[1]-1+dx];n=n+q[1+dy:q.shape[0]-1+dy,1+dx:q.shape[1]-1+dx]
        new=(~k)&(n>0);rgb[new]=(s/np.maximum(n,1)[...,None])[new];k=k|new
    Image.fromarray(rgb.clip(0,255).astype('uint8')).save('hd/in/'+os.path.basename(f))
