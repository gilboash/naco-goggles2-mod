import sys,struct
b=open(sys.argv[1],'rb').read(); o=open(sys.argv[2],'wb'); i=n=fill=junk=0; seq=[]
while i+16<=len(b):
    if b[i:i+4]==b'FMG2':
        m,s,c,l=struct.unpack_from('<4I',b,i)
        if c==11520 and i+16+c<=len(b): o.write(b[i:i+16+c]); seq.append(s); i+=16+c; n+=1; continue
    if b[i:i+4]==b'FILL': i+=16; fill+=1; continue
    i+=16; junk+=1
g=[y-x-1 for x,y in zip(seq,seq[1:])]; print('records',n,'fill',fill,'other 16-byte steps',junk,'| lost',sum(g),'of',seq[-1]-seq[0]+1,'| gaps back in seq',sum(x<0 for x in g))
