import glob,os,struct,sys
import numpy as np
from PIL import Image,ImageFont,ImageDraw
os.makedirs('hd/pack',exist_ok=True)
cob=open('data/ua/ASCEND01.COB','rb').read()
def member(path,name):
    d=open(path,'rb').read();n=struct.unpack_from('<I',d)[0]
    for i in range(n):
        if d[4+i*50:54+i*50].split(b'\0')[0].decode('latin1').lower()==name:
            o=struct.unpack_from('<I',d,4+n*50+i*4)[0];e=struct.unpack_from('<I',d,4+n*50+i*4+4)[0] if i+1<n else len(d);return d[o:e]
pal=np.frombuffer(member('data/ua/ASCEND01.COB','data\\game.pal') or member('data/ua/ASCEND02.COB','data\\game.pal'),dtype=np.uint8).reshape(256,3).astype(int)*255//63
for f in glob.glob('hd/lo/*.png'):
    b=os.path.basename(f);lo=np.array(Image.open(f).convert('RGBA'));up=np.array(Image.open('hd/up/'+b).convert('RGB'));h,w=lo.shape[:2]
    a=np.array(Image.fromarray(lo[...,3]).resize((w*4,h*4),Image.BICUBIC)).astype(float)
    a=np.clip((a/255-.5)*2+.5,0,1)*255
    if (lo[...,3]==255).all():a[:]=255
    fl=np.array(Image.open('hd/in/'+b).convert('RGB')).astype(int).reshape(-1,3)
    idx=np.empty(len(fl),np.uint8);u,inv=np.unique(fl,axis=0,return_inverse=True);inv=inv.reshape(-1)
    near=np.array([np.argmin(((pal-c)**2).sum(1)) for c in u],np.uint8);idx=near[inv].reshape(h,w).repeat(4,0).repeat(4,1)
    with open('hd/pack/'+b[:-4]+'.hd','wb') as o:o.write(struct.pack('<2I',w*4,h*4)+np.dstack([up,a.astype(np.uint8)]).tobytes()+idx.tobytes())
for name,ttfsize in(('smfont',0),('bigfont',0)):
    d=member('data/ua/ASCUA01.COB',f'data\\{name}.fnt');cnt,H,tr=struct.unpack_from('<3I',d,4);G=[]
    for c in range(cnt):
        o=struct.unpack_from('<I',d,16+c*4)[0];w=struct.unpack_from('<I',d,o)[0];G.append(np.frombuffer(d,np.uint8,w*H,o+4).reshape(H,w)!=tr)
    ys=np.where(G[72].any(1))[0];top,base=ys[0],ys[-1]+1;K=4;Q=8
    size=10
    while True:
        F=ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf',size);F.set_variation_by_name('SemiCondensed');bb=F.getbbox('H',anchor='ls')
        if -bb[1]>=(base-top)*K*Q:break
        size+=4
    extra=3
    with open(f'hd/pack/{name}.hdf','wb') as o:
        o.write(struct.pack('<3I',cnt,H,extra))
        for c in range(cnt):
            g=G[c];w=g.shape[1];cw,ch=w*K,(H+extra)*K;cell=np.zeros((ch,cw),np.uint8)
            if w and g.any() and c>32:
                xs=np.where(g.any(0))[0];ox0,ox1=xs[0]*K,(xs[-1]+1)*K;chs=bytes([c]).decode('cp1251','ignore')
                if chs:
                    b=F.getbbox(chs,anchor='ls');im=Image.new('L',(max(1,b[2]-b[0]),(H+extra)*K*Q));ImageDraw.Draw(im).text((-b[0],base*K*Q),chs,font=F,fill=255,anchor='ls')
                    tw=max(1,min(round((b[2]-b[0])/Q),ox1-ox0));tw=max(tw,round((ox1-ox0)*.8)) if ox1-ox0>8 else tw;im=im.resize((tw,ch),Image.LANCZOS);x=(ox0+ox1-tw)//2;cell[:,x:x+tw]=np.array(im)
            o.write(cell.tobytes())
    print(name,H,'cap',top,base,'ttf',size)
