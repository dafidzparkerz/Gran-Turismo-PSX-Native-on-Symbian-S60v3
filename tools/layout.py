# layout.py PROG [pc|arm]: is the data of every unit laid out as in the original program?  prints units that are not found in one piece, and the gaps between units
import sys,re,struct,os
sys.path.insert(0,'tools');import build
P=sys.argv[1];T=sys.argv[2] if len(sys.argv)>2 else 'pc'
e=open('build/ref/%s.ram'%P,'rb').read();base=0x80000000;LO=int(os.environ.get('LO','10000'),16);e=b'\xee'*LO+e[LO:]
def secs(f):
    d=open(f,'rb').read();so,=struct.unpack_from('<I',d,32);n,=struct.unpack_from('<H',d,48);sx,=struct.unpack_from('<H',d,50)
    S=[list(struct.unpack_from('<10I',d,so+40*i)) for i in range(n)];st=S[sx][4]
    nm=lambda o,b:d[b+o:d.index(b'\0',b+o)].decode()
    r={}
    sym=[]
    for i,s in enumerate(S):
        if s[1]==2:
            for k in range(s[4],s[4]+s[5],16):
                a,v,z,inf,oth,sh=struct.unpack_from('<IIIBBH',d,k);sym.append((nm(a,S[s[6]][4]),v,z,sh))
    for i,s in enumerate(S):
        name=nm(s[0],st)
        if s[1]==1 and name in('.data','.sdata') and s[5]:
            m=bytearray(b'\1')*s[5]
            for q in S:
                if q[1]==9 and q[7]==i:
                    for k in range(q[4],q[4]+q[5],8):
                        o,=struct.unpack_from('<I',d,k);m[o:o+4]=b'\0'*4
            r[name]=(d[s[4]:s[4]+s[5]],m,sorted((v,z,a) for a,v,z,sh in sym if sh==i and a and z),s[8])
    return r
e=e[:int(os.environ.get('HI','98000'),16)]
def find(b,m):
    # look for the longest run of known bytes, then compare the rest
    runs=[(len(x.group()),x.start()) for x in re.finditer(b'\1+',bytes(m))]
    if not runs:return []
    n,o=max(runs,key=lambda r:(len(set(b[r[1]:r[1]+r[0]]))>1,r[0]));n=min(n,4000);k=b[o:o+n];r=[];i=e.find(k,LO)
    while i>=0 and len(r)<3000:
        a=i-o
        if a>=0 and a+len(b)<=len(e) and all(not q or e[a+j]==b[j] for j,q in enumerate(m)):r.append(a)
        i=e.find(k,i+1)
    return r
last=None;ok=bad=0
for u in build.units(P):
    f='build/%s/%s/%s.o'%(T,P,u.replace('/','_'))
    if not os.path.exists(f):continue
    for n,(b,m,sy,al) in secs(f).items():
        while b and False:pass
        h=find(b,m)
        if len(h)==1 or (h and last is not None and any(x>=last for x in h)):
            a=min((x for x in h if last is None or x>=last),default=h[0]);ok+=1
            if last is not None and 0!=a-last and abs(a-last)<64 and a-last>0 and a-last>=4:print('  gap %d before %s at %x'%(a-last,u,base+a))
            last=a+len(b)
        else:
            bad+=1;print('NOT AS ONE: %s (%d bytes, %d places)'%(u,len(b),len(h)))
            L=None
            for v,z,a in sy:
                q=find(b[v:v+z],m[v:v+z]);w=[x for x in q if last is None or x>=(L or last)][:1] or q[:1]
                print('     %+6d %5d %-44s %s'%(v,z,a,(hex(base+w[0])+(' step %d'%(w[0]-L) if L else '')) if w else 'absent'))
                if w:L=w[0]+z
            if L:last=L
print(P,ok,'units fine',bad,'not')
