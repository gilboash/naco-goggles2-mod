"""List the search channels recorded in the G2 radio DSP logs.

usage: dsp_channel_log.py dji_CPDSPA_NN.log ...   (from /blackbox/sdrs_log/dsp0_log on the goggles)
Record layout is inferred, not documented: magic f664, u16 length; kind 0x8097 holds tick and channel.
"""
import sys,struct,collections,itertools
sys.argv,ps=sys.argv[:1],sys.argv[1:]
def recs(b):
    i=0
    while i+16<=len(b):
        if b[i:i+2]!=b'\xf6\x64':
            i=b.find(b'\xf6\x64',i+1)
            if i<0: return
            continue
        L=struct.unpack_from('<H',b,i+2)[0]
        if L<16 or L>4096: i+=2; continue
        yield b[i:i+L]; i+=L
for p in ps:
    ev=[];tm=[]; other=collections.Counter()
    for x in recs(open(p,'rb').read()):
        k=x[12:16].hex()
        if len(x)>=36:
            t=struct.unpack_from('<I',x,24)[0] if len(x)>=28 else 0
        if k=='009780b4' and len(x)>=36:
            v=struct.unpack_from('<14H',x,24); ev.append((struct.unpack_from('<I',x,24)[0],struct.unpack_from('<H',x,32)[0],x[34:36].hex()))
        elif k!='005080b4':
            for o in range(16,len(x)-1,2):
                h=struct.unpack_from('<H',x,o)[0]
                if h in(2560,2626): other[(k,o,h)]+=1
    c=collections.Counter(e[1] for e in ev); print("==",p,"0x8097 events",len(ev),"channels",dict(c.most_common(6)))
    runs=[(ch,len(list(g))) for ch,g in itertools.groupby(e[1] for e in ev)]
    print("   channel changes",len(runs)-1,"first runs",runs[:10]); 
    d=[(b[0]-a[0])&0xffffffff for a,b in zip(ev,ev[1:])]; print("   tick step between events (common)",collections.Counter(d).most_common(5)); print("   sample",ev[20:28]); print("   elsewhere",other.most_common(6))
