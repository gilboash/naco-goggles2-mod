import torch,numpy as np,sys
a,sd=torch.load(sys.argv[1]); S,C,L,K,ki=a; assert K==3 and ki==1; g=lambda k:sd[k].float().cpu().numpy()
def arr(n,x): return 'static const float16_t %s[%d] __attribute__((aligned(16))) = {%s};\n'%(n,x.size,','.join('%.5g'%v for v in x.ravel()))
o='/* made by tools/fm_net/export.py: trained weights of fm_net.h */\n#include <arm_neon.h>\n#define FN_S %d\n#define FN_C %d\n#define FN_L %d\n'%(S,C,L); dil=[[1,2,4,1,2,4][i%6] for i in range(L)]
o+='#define FN_REACH %d\nstatic const int fn_dil[%d] = {%s};\n'%(sum(dil),L,','.join(map(str,dil)))
o+=arr('fn_wi',g('i.weight').transpose(1,2,0).reshape(3*S,C))+arr('fn_bi',g('i.bias'))        # [3 kinds][S][C]
o+=arr('fn_wd',np.stack([g(f'd.{i}.weight')[:,0].T for i in range(L)]))+arr('fn_bd',np.stack([g(f'd.{i}.bias') for i in range(L)]))
o+=arr('fn_wm',np.stack([g(f'm.{i}.weight')[:,:,0].T for i in range(L)]))+arr('fn_bm',np.stack([g(f'm.{i}.bias') for i in range(L)]))
o+=arr('fn_wo',g('o.weight')[:,:,0].T)+arr('fn_bo',g('o.bias')); open(sys.argv[2],'w').write(o)
