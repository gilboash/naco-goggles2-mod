import sys; m,src,dst=sys.argv[1:4]; sys.argv=['train','x','1','1','0']
import torch,numpy as np
from train import Net
ch,L,sd=torch.load(m); net=Net(ch,L); net.load_state_dict(sd); net.to('mps').eval()
dt=np.dtype([('h','<u4',4),('s','i1',11520)]); a=np.fromfile(src,dt); s=a['s'].reshape(-1); P=512; N=1<<17; o=np.empty_like(s); x=np.pad(s.astype(np.float32)/128,(P,P+N))
with torch.no_grad():
    for i in range(0,len(s),N):
        c=net(torch.tensor(x[i:i+N+2*P])[None].to('mps'))[0,P:P+N].cpu().numpy(); k=min(N,len(s)-i); y=np.round((x[i+P:i+P+k]+c[:k])*128); o[i:i+k]=((y+128)%256-128).astype(np.int8)
a['s']=o.reshape(a['s'].shape); a.tofile(dst); d=((o.astype(int)-s+128)%256-128); print('changed by rms %.1f steps'%np.sqrt((d**2.).mean()))
