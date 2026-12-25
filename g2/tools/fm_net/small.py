import torch,numpy as np,sys,time,torch.nn as nn,torch.nn.functional as F
class SNet(nn.Module):
    """works on blocks of S samples: C values a block, L layers (a short look along time per value, then all values mixed)"""
    def __init__(s,S,C,L,K=3,ki=3):
        super().__init__(); s.a=(S,C,L,K,ki); s.i=nn.Conv1d(3,C,S*ki,stride=S,padding=S*(ki//2)); s.d=nn.ModuleList([nn.Conv1d(C,C,K,padding=(K//2)*[1,2,4,1,2,4][i%6],dilation=[1,2,4,1,2,4][i%6],groups=C) for i in range(L)])
        s.m=nn.ModuleList([nn.Conv1d(C,C,1) for _ in range(L)]); s.o=nn.Conv1d(C,S,1)
    def macs(s): S,C,L,K,ki=s.a; return 3*ki*C+L*(C*C+K*C)/S+C
    def forward(s,x):
        a=x*np.pi; h=F.relu(s.i(torch.stack([x,torch.sin(a),torch.cos(a)],1)))
        for d,m in zip(s.d,s.m): h=h+F.relu(m(d(h)))
        return s.o(h).transpose(1,2).reshape(len(x),-1)
wrap=lambda e:(e+1)%2-1
def report(net,dev,tag):
    v=np.load('val.npz'); vg=torch.tensor(v['g']).float()/128; vw=torch.tensor(v['w'].astype(np.float32))/128; vo=v['o']>0; n=vg.shape[1]//16*16; vg,vw=vg[:,:n],vw[:,:n]
    with torch.no_grad(): c=torch.cat([net(vg[k:k+50].to(dev)).cpu() for k in range(0,len(vg),50)])
    r=[]
    for q in (~vo,vo):
        for x in (vg,vg+c):
            e=wrap(x-vw)[torch.tensor(q)][:,64:-64].numpy()*128; s=np.lib.stride_tricks.sliding_window_view(e,8,axis=1).mean(2); r+=['%.2f/%.2f'%(np.sqrt((e**2).mean()),np.sqrt((s**2).mean()))]
    print(tag,'rms/slow  quiet %s -> %s   loud %s -> %s'%tuple(r),flush=True)
if __name__=='__main__':
    dev='mps'; d=np.load('tr.npz'); g=torch.tensor(d['g']); w=torch.tensor(d['w'].astype(np.float32))
    for spec in sys.argv[2:]:
        S,C,L,K,ki=map(int,spec.split(',')); T=float(sys.argv[1])*60; torch.manual_seed(1); net=SNet(S,C,L,K,ki).to(dev); op=torch.optim.AdamW(net.parameters(),3e-3,weight_decay=1e-4); t0=time.time(); it=0
        while time.time()-t0<T:
            for q in op.param_groups: q['lr']=3e-3*.5*(1+np.cos(np.pi*min(1,(time.time()-t0)/T)))+1e-5
            i=torch.randint(0,len(g),(96,)); o=int(torch.randint(0,g.shape[1]-2048,(1,))); x=(g[i,o:o+2048].float()/128).to(dev); y=(w[i,o:o+2048]/128).to(dev)
            e=wrap(x+net(x)-y)[:,64:-64]; s=F.avg_pool1d(e[:,None],8,4)[:,0]; l=torch.sqrt(e*e+1e-4).mean()+2*torch.sqrt(s*s+1e-5).mean(); op.zero_grad(); l.backward(); nn.utils.clip_grad_norm_(net.parameters(),1); op.step(); it+=1
        torch.save((net.a,net.state_dict()),'s_%s.pt'%spec.replace(',','_')); report(net.eval(),dev,'%s macs %.0f its %d'%(spec,net.macs(),it))
