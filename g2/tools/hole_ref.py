import sys,struct,numpy as np
sys.path.insert(0,sys.argv[1]); from harm import load   # harm.py: with the captures, goggles-backups/g2-wave-20261222
import importlib.util
def wrap(a): return (a+np.pi)%(2*np.pi)-np.pi
def fill_blk(z,fc=.2,ratio=3,B=8,centre=1):
    """as the radio would: the slow part from sums of B pair-samples, held over the block. acc' = D acc' + K S"""
    w=2*np.pi*fc/7.68; l=w/ratio; k=w-l; d=1-l; D=d**B; K=k*(1-D)/(1-d)/B      # so that a constant input gives k/l z
    n=len(z)//B*B; S=z[:n].reshape(-1,B).sum(1); a=0j; out=z.copy(); c=np.empty(len(S),complex)
    for i,s in enumerate(S):
        new=D*a+K*s; c[i]=(a+new)/2 if centre else a; a=new
    out[:n]=z[:n]+np.repeat(c,B); return out
def fill_ref(z,fc=.2,ratio=3):
    w=2*np.pi*fc/7.68; l=w/ratio; a=0j; o=np.empty_like(z)
    for i,v in enumerate(z): o[i]=v+a; a=(1-l)*a+(w-l)*v
    return o
def jumps(z):
    f=wrap(np.diff(np.angle(z))); g=abs(wrap(np.diff(f)))*128/np.pi; return (g>80).mean()*100,g.mean()
if __name__=='__main__':
    for fn,rx in((sys.argv[2],1),(sys.argv[3],0),(sys.argv[3],1)):
        L=load(fn)[rx]; lv=np.array([abs(x).mean() for x in L]); x=np.concatenate(L); z=x[::2]+x[1::2]
        q=np.repeat(lv<2300,11520)[1:-1]; 
        def sc(y):
            f=wrap(np.diff(np.angle(y))); g=abs(wrap(np.diff(f)))*128/np.pi; return '%.2f/%.2f'%((g[q]>80).mean()*100,(g[~q]>80).mean()*100)
        print(fn.split('_')[-1][:-4],'rx%d'%(rx+1),'whole burst, jumps %% quiet/loud: as is %s | exact x3 %s | block 8 centred %s | block 8 late %s | block 16 centred %s | block 8 x4 %s | block 8 corner .3 x3 %s'%(sc(z),sc(fill_ref(z)),sc(fill_blk(z)),sc(fill_blk(z,centre=0)),sc(fill_blk(z,B=16)),sc(fill_blk(z,ratio=4)),sc(fill_blk(z,fc=.3))))
