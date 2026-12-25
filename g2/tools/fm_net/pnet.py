import torch,numpy as np,sys,time,torch.nn as nn,torch.nn.functional as F
from small import wrap,report
class PNet(nn.Module):
    """spec S,C,L,ki,feat,gate,dil: feat 1 = also the added-up phase x4 (sin, cos); gate 1 = half of the values are products"""
    def __init__(s,S,C,L,ki,feat,gate,dil):
        super().__init__(); s.a=(S,C,L,ki,feat,gate,dil); D={0:[1,2,4,1,2,4],1:[1,2,4,8,1,2],2:[1,4,16,1,4,16],3:[1,2,4,8,16,1]}[dil]; ni=3+2*feat
        s.i=nn.Conv1d(ni,C,S*ki,stride=S,padding=S*(ki//2)); s.d=nn.ModuleList([nn.Conv1d(C,C,3,padding=D[i],dilation=D[i],groups=C) for i in range(L)]); s.m=nn.ModuleList([nn.Conv1d(C,C,1) for _ in range(L)]); s.o=nn.Conv1d(C,S,1)
    def macs(s): S,C,L,ki,f,g,d=s.a; return (3+2*f)*ki*C+L*(C*C+3*C)/S+C
    def act(s,u):
        if not s.a[5]: return F.relu(u)
        p,q=u.chunk(2,1); return torch.cat([F.relu(p),p*q.clamp(-2,2)],1)
    def forward(s,x):
        a=x*np.pi; f=[x,torch.sin(a),torch.cos(a)]
        if s.a[4]: c=torch.remainder(torch.cumsum(torch.round(x*128),1),256)*(4*np.pi/128); f+=[torch.sin(c),torch.cos(c)]
        h=s.act(s.i(torch.stack(f,1)))
        for d,m in zip(s.d,s.m): h=h+s.act(m(d(h)))
        return s.o(h).transpose(1,2).reshape(len(x),-1)
def train(net,mins,name,dev='mps',lr=3e-3,data='tr.npz',crop=2048,bs=96):
    d=np.load(data); g=torch.tensor(d['g']); w=torch.tensor(d['w'].astype(np.float32)); op=torch.optim.AdamW(net.parameters(),lr,weight_decay=1e-4); t0=time.time(); it=0; T=mins*60
    while time.time()-t0<T:
        r=(time.time()-t0)/T
        for q in op.param_groups: q['lr']=lr*min(1,it/300+.05)*.5*(1+np.cos(np.pi*min(1,r)))+1e-5
        i=torch.randint(0,len(g),(bs,)); o=int(torch.randint(0,g.shape[1]-crop,(1,))); x=(g[i,o:o+crop].float()/128).to(dev); y=(w[i,o:o+crop]/128).to(dev)
        e=wrap(x+net(x)-y)[:,128:-128]; s=F.avg_pool1d(e[:,None],8,4)[:,0]; l=torch.sqrt(e*e+1e-4).mean()+2*torch.sqrt(s*s+1e-5).mean(); op.zero_grad(); l.backward(); nn.utils.clip_grad_norm_(net.parameters(),1); op.step(); it+=1
    torch.save((net.a,net.state_dict()),name); return it
if __name__=='__main__':
    for sp in sys.argv[2:]:
        torch.manual_seed(1); n=PNet(*map(int,sp.split(','))).to('mps'); it=train(n,float(sys.argv[1]),'p_%s.pt'%sp.replace(',','_')); report(n.eval(),'mps','%s macs %.0f its %d'%(sp,n.macs(),it))
