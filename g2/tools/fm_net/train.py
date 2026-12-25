import torch,numpy as np,sys,time,torch.nn as nn,torch.nn.functional as F
name,ch,layers,mins=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),float(sys.argv[4]); dev='mps'
class Net(nn.Module):
    def __init__(s,ch,L):
        super().__init__(); s.i=nn.Conv1d(3,ch,5,padding=2); s.l=nn.ModuleList([nn.Conv1d(ch,ch,5,padding=2*(1+i%4)**1*1 if 0 else 2*[1,2,4,8][i%4],dilation=[1,2,4,8][i%4]) for i in range(L)]); s.m=nn.ModuleList([nn.Conv1d(ch,ch,1) for _ in range(L)]); s.o=nn.Conv1d(ch,1,1)
    def forward(s,x):                               # x: steps/128
        a=x*np.pi; h=F.relu(s.i(torch.stack([x,torch.sin(a),torch.cos(a)],1)))
        for l,m in zip(s.l,s.m): h=h+m(F.relu(l(h)))
        return s.o(h)[:,0]
if __name__=='__main__':
    d=np.load('tr.npz'); g=torch.tensor(d['g']).float()/128; w=torch.tensor(d['w'].astype(np.float32))/128; v=np.load('val.npz'); vg=torch.tensor(v['g']).float()/128; vw=torch.tensor(v['w'].astype(np.float32))/128; vo=v['o']>0
    wrap=lambda e:(e+1)%2-1
    net=Net(ch,layers).to(dev); print('params',sum(p.numel() for p in net.parameters())); T=mins*60; t0=time.time(); op=torch.optim.AdamW(net.parameters(),2e-3); it=0
    def loss(e):                                    # per-sample, and again for the slow part (brightness)
        s=F.avg_pool1d(e[:,None],8,4)[:,0]; return (torch.sqrt(e*e+1e-4)).mean()+2*(torch.sqrt(s*s+1e-5)).mean()
    while time.time()-t0<T:
        for q in op.param_groups: q['lr']=2e-3*.5*(1+np.cos(np.pi*min(1,(time.time()-t0)/T)))+1e-5
        i=torch.randint(0,len(g),(32,)); o=int(torch.randint(0,g.shape[1]-2048,(1,))); x=g[i,o:o+2048].to(dev); y=w[i,o:o+2048].to(dev)
        e=wrap(x+net(x)-y)[:,64:-64]; l=loss(e); op.zero_grad(); l.backward(); nn.utils.clip_grad_norm_(net.parameters(),1); op.step(); it+=1
        if it%1000==0: print(it,'%.0fs'%(time.time()-t0),'%.4f'%l.item(),flush=True)
    net.eval(); R=[]
    with torch.no_grad():
        for k in range(0,len(vg),20): R.append(net(vg[k:k+20].to(dev)).cpu())
    c=torch.cat(R); torch.save((ch,layers,net.state_dict()),name+'.pt')
    for n,q in (('quiet',~vo),('loud',vo)):
        for m,x in (('before',vg),('after',vg+c)):
            e=wrap(x-vw)[torch.tensor(q)][:,64:-64].numpy()*128; k=np.ones(8)/8; s=np.apply_along_axis(lambda r:np.convolve(r,k,'valid'),1,e); print(n,m,'rms %.2f median %.2f big>12 %.2f%% slow rms %.2f'%(np.sqrt((e**2).mean()),np.median(abs(e)),100*(abs(e)>12).mean(),np.sqrt((s**2).mean())))
