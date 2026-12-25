"""Simulated radio: clean composite video -> FM -> overloaded stage -> channel filter -> centre gap -> int8 steps at 7.68 MS/s, with the perfect steps beside them."""
import numpy as np
OS=4; FI=15.36e6; FS=FI*OS; FSC=3579545.45; TL=63.5556e-6
def lowpass(n,fc,fs,beta=6): 
    t=np.arange(n)-(n-1)/2; h=2*fc/fs*np.sinc(2*fc/fs*t)*np.kaiser(n,beta); return h/h.sum()
def conv(x,h):
    n=len(x)+len(h)-1; m=int(2**np.ceil(np.log2(n))); y=np.fft.ifft(np.fft.fft(x,m)*np.fft.fft(h,m))[:n]; d=(len(h)-1)//2; return y[d:d+len(x)]
def composite(img,n,rng,noise=0):
    """n samples at FS of NTSC lines whose picture rows come from img (H,W,3 in 0..1), in IRE"""
    H,W,_=img.shape; t=np.arange(n)/FS+rng.uniform(0,TL); ln=np.floor(t/TL).astype(int); lt=t-ln*TL; r0=rng.integers(0,H)
    Y=img@np.array([.299,.587,.114]); U=.492*(img[...,2]-Y); V=.877*(img[...,0]-Y)
    k=np.array([.25,.5,.25]); f=lambda a:np.apply_along_axis(lambda r:np.convolve(np.pad(r,4,mode='edge'),np.ones(9)/9,'valid'),1,a); U=f(U); V=f(V)
    w=2*np.pi*FSC*(1+rng.uniform(-3e-5,3e-5))*t+rng.uniform(0,6.28); row=(r0+ln*2)%H; x=(lt-9.4e-6)/52.6e-6*(W-1); a=(x>=0)&(x<W-1); xi=np.clip(x.astype(int),0,W-2); fr=x-xi
    g=lambda P:P[row,xi]*(1-fr)+P[row,xi+1]*fr; ire=np.where(a,7.5*rng.integers(0,2)+92.5*(g(Y)+g(U)*np.sin(w)+g(V)*np.cos(w)),0.)
    ire[lt<4.7e-6]=-40; b=(lt>5.3e-6)&(lt<7.9e-6); ire[b]=-20*np.sin(w[b]); h=lowpass(4*OS*4+1,rng.uniform(5,6.5)*1e6,FS); return conv(ire,h).real
def radio(ire,rng,blank=-2.1,khz=54.,over=0.,cnr=30.,skew=0.,hp=.16,sec=True,fill=False,edge=4.8,iq=False):
    f=(blank+ire*khz/1e3)*1e6; ph=2*np.pi*np.cumsum(f)/FS+rng.uniform(0,6.28); n=len(ph); z=np.exp(1j*ph)
    s=10**(-cnr/20)*np.sqrt(FS/9.6e6/2); z=z+s*(rng.normal(size=n)+1j*rng.normal(size=n))
    if over>0: c=1/over; z=(np.clip(z.real,-c,c)+1j*np.clip(z.imag,-c,c))/c*np.exp(1j*skew)
    z=conv(z,lowpass(8*OS*4+1,edge*1e6,FS))[::OS]
    if hp>0: a=np.exp(-2*np.pi*hp*1e6/FI); import scipy.signal as S; z=S.lfilter([(1+a)/2,-(1+a)/2],[1,-a],z)
    if over>0 and sec: z=z/np.sqrt((abs(z)**2).mean())*4600; z=np.clip(np.round(z.real),-4095,4095)+1j*np.clip(np.round(z.imag),-4095,4095)
    if iq: return z
    p=z[:len(z)//2*2].reshape(-1,2).sum(1)
    if fill:                                                    # the sender's pickf: slow part of 4 pair sums put back
        q=p[:len(p)//4*4].reshape(-1,4).sum(1); D,K=.799046,.100477; ac=S.lfilter([K],[1,-D],q); pr=np.r_[0,ac[:-1]]; p=p[:len(q)*4]+np.repeat((ac+pr)/2,4)
    st=np.angle(p[1:]*np.conj(p[:-1]))/np.pi*128; got=np.clip(np.round(st),-128,127)
    pc=ph[(OS-1)//2::OS]; m=len(p); pm=(pc[:2*m:2]+pc[1:2*m:2])/2; want=(pm[1:]-pm[:-1])/np.pi*128; return got.astype(np.float32),want.astype(np.float32)
