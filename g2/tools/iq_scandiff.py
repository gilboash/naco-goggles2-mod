#!/usr/bin/env python3
# find u16 words that take >=2 distinct values in the dwell-nf range across snapshots
import sys,struct,glob
import numpy as np
files=sorted(sys.argv[2:]); base=int(sys.argv[1],0)
snaps=[np.frombuffer(open(f,'rb').read(),'<u2') for f in files]
m=min(len(s) for s in snaps); snaps=[s[:m] for s in snaps]
A=np.array(snaps)  # [nsnap, nword16]
LO,HI=0x9c0,0xa70   # nf 5726..5902-ish window around the dwells
inrange=((A>=LO)&(A<=HI))
# a candidate: appears in-range in some snaps, and varies across snaps
vary=(A.max(0)!=A.min(0)) & inrange.any(0)
cand=np.where(vary & (inrange.sum(0)>=1))[0]
print(f"{len(files)} snaps x {m} u16 words from {base:#x}; candidates toggling in nf range:")
for i in cand:
    vals=A[:,i]
    if len(set(vals.tolist()))>=2 and inrange[:,i].sum()>=1:
        addr=base+2*i; mhz=[5470+int(v)-2284 if LO<=v<=HI else '.' for v in vals]
        print(f"  {addr:#010x} (u16[{i}]): "+" ".join(f'{v:#06x}' for v in vals)+"  MHz:"+str(mhz))
