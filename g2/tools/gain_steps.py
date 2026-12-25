"""Level of both receivers along raw captures of pigeon_burst: shows DJI's gain steps. usage: gain_steps.py BURST.bin..."""
import sys,numpy as np
def run(f):
    HALF=23040; R=16+2*2*HALF*2; b=np.memmap(f,dtype=np.uint8,mode='r'); n=len(b)//R; L=np.zeros((n,2)); C=np.zeros((n,2))
    for k in range(n):
        for rx in (0,1):
            o=k*R+16+rx*2*HALF*2; s=np.frombuffer(b[o:o+2*HALF*2],dtype='<i2').astype(float); L[k,rx]=np.sqrt((s**2).mean()*2); C[k,rx]=(abs(s)>=4090).mean()*100
    db=20*np.log10(np.maximum(L,1)); print(f.split('/')[-1],'halves',n)
    # segments: a change of > 3 dB in either receiver's 3-half median
    m=np.stack([np.median(np.stack([db[np.clip(np.arange(n)+j,0,n-1)] for j in(-1,0,1)]),0)[:,r] for r in(0,1)],1); cut=[0]+[k for k in range(1,n) if (abs(m[k]-m[k-1])>3).any()]+[n]
    for a,e in zip(cut,cut[1:]):
        if e-a>=6: print('  %5.1f..%5.1f ms: rx1 %5.1f dB (at limit %4.1f%%)  rx2 %5.1f dB (at limit %4.1f%%)'%(a*1.5,e*1.5,np.median(db[a:e,0]),np.median(C[a:e,0]),np.median(db[a:e,1]),np.median(C[a:e,1])))
for f in sys.argv[1:]: run(f)
