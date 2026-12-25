import sys,torch,numpy as np
m,src,dst=sys.argv[1:4]; from small import SNet
a,sd=torch.load(m); net=SNet(*a); net.load_state_dict(sd); net.to('cpu').eval()
dt=np.dtype([('h','<u4',4),('s','i1',11520)]); r=np.fromfile(src,dt); s=r['s'].reshape(-1); P=512; N=1<<18; o=np.empty_like(s); x=np.pad(s.astype(np.float32)/128,(P,P+N))
with torch.no_grad():
    for i in range(0,len(s),N): c=net(torch.tensor(x[i:i+N+2*P])[None])[0,P:P+N].numpy(); k=min(N,len(s)-i); y=np.round((x[i+P:i+P+k]+c[:k])*128); o[i:i+k]=((y+128)%256-128).astype(np.int8)
r['s']=o.reshape(r['s'].shape); r.tofile(dst)
