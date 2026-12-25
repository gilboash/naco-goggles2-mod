import numpy as np,sim,sys,glob
from multiprocessing import Pool
from PIL import Image,ImageDraw,ImageFont
FONT=[ImageFont.truetype('/System/Library/Fonts/Menlo.ttc',k) for k in (12,16,20,26)]
FR=[np.asarray(Image.open(f).convert('RGB'),np.float32)/255 for f in sorted(glob.glob('fr/*.png'))]
def image(rng):
    H,W=240,720; k=rng.integers(0,10)
    if k<5:
        a=FR[rng.integers(len(FR))]; h,w,_=a.shape; s=rng.uniform(.6,1); y=rng.integers(0,int(h*(1-s))+1); x=rng.integers(0,int(w*(1-s))+1); a=a[y:y+int(h*s),x:x+int(w*s)]
        a=np.asarray(Image.fromarray((a*255).astype(np.uint8)).resize((W,H),Image.BICUBIC),np.float32)/255
        a=a[:,::rng.choice([-1,1])]; a=a@(np.eye(3)*rng.uniform(.6,1.2)+rng.normal(0,.12,(3,3))); a=np.clip(a,0,1)**rng.uniform(.5,1.8)*rng.uniform(.5,1)+rng.uniform(0,.25)
    else:
        a=np.ones((H,W,3))*rng.uniform(0,1,3)*.8; yy,xx=np.mgrid[0:H,0:W]; a=a+((xx/W)*rng.uniform(-.8,.8)+(yy/H)*rng.uniform(-.8,.8))[...,None]*rng.uniform(.3,1,3)
        for _ in range(rng.integers(3,40)):
            y,x=rng.integers(0,H),rng.integers(0,W); h,w=(rng.exponential([40,40])+2).astype(int); c=rng.uniform(0,1,3) if rng.random()<.6 else np.ones(3)*rng.choice([0,1,rng.random()])
            if rng.random()<.5: a[y:y+h,x:x+w]=c
            else: q=((yy-y)/h)**2+((xx-x)/w)**2<1; a[q]=c+((xx[q]-x)/w*rng.uniform(-.4,.4))[:,None]
        a=a+rng.normal(0,rng.uniform(0,.04),a.shape)
    a=np.clip(a,0,1).astype(np.float32); u=rng.random()
    if u<.35: a=a+rng.normal(0,rng.uniform(.02,.12),(H,W,1))                                     # fine grey texture
    elif u<.5: a=a+rng.uniform(.05,.3)*np.sign(np.sin(np.arange(W)*2*np.pi/rng.uniform(4.5,16)))[None,:,None]*(rng.random((H,1,1))<.4)
    if rng.random()<.5:                                                                           # OSD text: white with a black edge
        im=Image.fromarray((np.clip(a,0,1)*255).astype(np.uint8)); d=ImageDraw.Draw(im)
        for _ in range(rng.integers(2,14)):
            t=''.join(rng.choice(list('0123456789ABCDEFGHKLMNRSTUV<>.:-% ')) for _ in range(rng.integers(2,12))); d.text((rng.integers(0,W-60),rng.integers(0,H-20)),t,fill=(255,)*3,font=FONT[rng.integers(len(FONT))],stroke_width=int(rng.integers(0,3)),stroke_fill=(0,0,0))
        a=np.asarray(im,np.float32)/255
    return np.clip(a,0,1)
def one(s):
    rng=np.random.default_rng(s); ire=sim.composite(image(rng),92160+32,rng); loud=rng.random()<.6
    kw=dict(blank=rng.uniform(-3.0,-1.2),khz=rng.uniform(46,60),cnr=rng.uniform(20,42),hp=rng.uniform(.1,.2),edge=rng.uniform(4.5,5),fill=rng.random()<.5)
    if loud: kw.update(over=rng.uniform(1.8,4.5),skew=rng.uniform(-.09,.03))
    g,w=sim.radio(ire,rng,**kw); return g[64:11456],w[64:11456],kw.get('over',0),kw['fill'],kw['blank'],kw['khz']
if __name__=='__main__':
    n=int(sys.argv[1]); s0=int(sys.argv[2])
    with Pool(6) as p: r=p.map(one,range(s0,s0+n),chunksize=8)
    m=min(len(x[0]) for x in r); np.savez(sys.argv[3],g=np.stack([x[0][:m] for x in r]).astype(np.int8),w=np.stack([x[1][:m] for x in r]).astype(np.float16),o=np.array([x[2] for x in r]),f=np.array([x[3] for x in r]),b=np.array([x[4] for x in r]),k=np.array([x[5] for x in r])); print(m,len(r))
