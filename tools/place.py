# place.py PROG...: src/layout/PROG.txt = where the original has each of its variables (offset, unit, section), found by comparing
# build/pc/PROG/*.o with a memory picture of the original taken at its start (build/ref/PROG.ram)
import sys,re,struct,os,bisect
sys.path.insert(0,'tools');import build
BOUNDS={'BOOT':(0x1e2f0,0x37cd4),'GTOS':(0x4b2e0,0x756c4),'GTMENU':(0x4f850,0x7d234),'GTMAIN':(0x8b848,0xb38f4),'GTEND':(0x23840,0x42378)}
class V:pass
def variables(f,u):
    d=open(f,'rb').read();so,=struct.unpack_from('<I',d,32);n,sx=struct.unpack_from('<HH',d,48);S=[struct.unpack_from('<10I',d,so+40*i) for i in range(n)];st=S[sx][4];r=[]
    rel={}
    for q in S:
        if q[1]==9:rel.setdefault(q[7],[]).extend(struct.unpack_from('<II',d,k) for k in range(q[4],q[4]+q[5],8));sy=S[q[6]][4]
    for i,s in enumerate(S):
        name=d[st+s[0]:d.index(b'\0',st+s[0])].decode()
        if s[1]==1 and name.startswith('.data') and s[5]:
            v=V();v.u=u;v.s=name;v.b=d[s[4]:s[4]+s[5]];v.m=bytearray(b'\1')*s[5];v.al=max(1,s[8]);v.at=None;v.rel=len(rel.get(i,[]))
            v.t=[]                               # (place, start of what the pointer there points to)
            for o,inf in rel.get(i,[]):
                v.m[o:o+4]=b'\0'*4;val,=struct.unpack_from('<I',d,sy+16*(inf>>8)+4);shn,=struct.unpack_from('<H',d,sy+16*(inf>>8)+14)
                if 0<shn<n and S[shn][1]==1:
                    q=val+struct.unpack_from('<I',v.b,o)[0];w=d[S[shn][4]+q:S[shn][4]+min(q+16,S[shn][5])]
                    if S[shn][2]&0x20:w=w[:w.index(b'\0')+1] if b'\0' in w else w
                    elif any(q-4<x[0]<q+16 for x in rel.get(shn,[])) or S[shn][2]&4:w=b''
                    v.t.append((o,w))
            r.append(v)
    return r
def points(e,v,a):
    for o,w in v.t:
        t=struct.unpack_from('<I',e,a+o)[0]&0x1fffff
        if w and e[t:t+len(w)]!=w:return False
    return True
def cands(e,v,lo,hi,mx=100000):return [a for a in cands0(e,v,lo,hi,mx if not v.t else 100000) if points(e,v,a)][:mx]
def cands0(e,v,lo,hi,mx=100000):
    runs=[(len(set(v.b[x.start():x.end()]))>1,len(x.group()),x.start()) for x in re.finditer(b'\1+',bytes(v.m))];n=len(v.b);r=[]
    if not runs:            # only pointers
        return [a for a in range((lo+3)&~3,hi-n+1,4) if all(0x80010000<=struct.unpack_from('<I',e,a+k)[0]<0x80200000 for k in range(0,n,4))]
    _,l,o=max(runs);k=v.b[o:o+l];i=e.find(k,lo+o,hi)
    while i>=0 and len(r)<mx:
        a=i-o
        if a>=lo and a+n<=hi and a%min(v.al,4)==0 and all(not v.m[j] or e[a+j]==v.b[j] for j in range(n)) and all(0x80010000<=struct.unpack_from('<I',e,a+j)[0]<0x80200000 or not any(e[a+j:a+j+4]) for j in range(0,n&~3,4) if a%4==0 and not v.m[j]):r.append(a)
        i=e.find(k,i+1,hi)
    return r
def run(P):
    LO,HI=BOUNDS[P];e=open('build/ref/%s.ram'%P,'rb').read();U=[]
    for u in build.units(P):
        f='build/pc/%s/%s.o'%(P,u.replace('/','_'))
        if os.path.exists(f):
            v=variables(f,u)
            if v:U.append(v)
    # 1: variables that match in only one place are anchors, as long as the units stay in order
    A=[]
    for k,vs in enumerate(U):
        for v in vs:
            if len(v.b)>=8 and len(set(v.b))>2:
                c=cands(e,v,LO,HI,3)
                if len(c)==1:A.append((k,c[0],v))
    best=[];prev=[-1]*len(A)                 # longest run in order of units
    A.sort(key=lambda a:(a[0],a[1]));L=[1]*len(A)
    seq=[a[1] for a in A];tails=[];ti=[]
    for i,x in enumerate(seq):
        p=bisect.bisect_left(tails,x)
        if p==len(tails):tails.append(x);ti.append(i)
        else:tails[p]=x;ti[p]=i
        prev[i]=ti[p-1] if p else -1
    i=ti[-1] if ti else -1
    while i>=0:A[i][2].at=A[i][1];i=prev[i]
    miss=[];end=LO
    # 2: the others lie between their neighbours
    for k,vs in enumerate(U):
        nxt=min([v.at for w in U[k+1:] for v in w if v.at is not None],default=HI);busy=sorted((v.at,v.at+len(v.b)) for v in vs if v.at is not None)
        free=lambda a,n:all(a+n<=x or a>=y for x,y in busy)
        todo=[v for v in vs if v.at is None]
        for _ in range(4):
            for v in sorted(todo,key=lambda v:(-(len(set(v.b))>2),-len(v.b))):
                if v.at is not None:continue
                i=vs.index(v);lo=end;p=next((w for w in reversed(vs[:i]) if w.at is not None),None);q=next((w for w in vs[i+1:] if w.at is not None),None)
                c=[a for a in cands(e,v,end,nxt) if free(a,len(v.b))]
                if not c:continue
                pe=p.at+len(p.b) if p else end
                if len(c)>1 and _<2 and not(p and vs[i-1] is p):continue
                a=min(c,key=lambda a:(a<pe,abs(a-pe)));v.at=a;busy.append((a,a+len(v.b)));busy.sort()
        for i,v in enumerate(vs):                # changed by the program before the picture was taken: behind the one before
            if v.at is None:
                p=vs[i-1] if i else None;a=(p.at+len(p.b) if p and p.at is not None else end);al=max(min(v.al,4),1);a=(a+al-1)//al*al
                if len(v.b)>=4:a=(a+3)&~3
                same=sum(e[a+j]==v.b[j] or not v.m[j] for j in range(len(v.b))) if a+len(v.b)<=HI else 0
                if free(a,len(v.b)) and a+len(v.b)<=nxt:v.at=a;busy.append((a,a+len(v.b)));miss.append('%s %s %d bytes: put at %x, %d%% alike'%(v.u,v.s,len(v.b),a,100*same//len(v.b)))
                else:miss.append('%s %s %d bytes: NO PLACE (window %x-%x, relocs %d, anywhere %s; before it %s)'%(v.u,v.s,len(v.b),end,nxt,v.rel,[hex(x) for x in cands(e,v,LO,HI,5)],p and p.at and (p.s,hex(p.at),len(p.b))))
        for v in vs:
            if v.at is not None:end=max(end,v.at+len(v.b))
    for k,vs in enumerate(U):
        for v in vs:
            if v.at is None:
                near=[w.at for w in vs if w.at is not None] or [w.at for x in U[max(0,k-1):k+2] for w in x if w.at is not None];c=[a for a in cands(e,v,LO,HI) if all(a+len(v.b)<=w.at or a>=w.at+len(w.b) for x in U for w in x if w.at is not None)]
                if near and c:
                    a=min(c,key=lambda a:min(abs(a-x) for x in near))
                    if min(abs(a-x) for x in near)<600:v.at=a;miss=[m for m in miss if not m.startswith('%s %s '%(v.u,v.s))]
    al=sorted((v.at,v) for w in U for v in w if v.at is not None) if 0 else sorted([v for w in U for v in w if v.at is not None],key=lambda v:v.at)
    for x,y in zip(al,al[1:]):
        if x.at+len(x.b)>y.at:miss.append('OVERLAP %s %s / %s %s'%(x.u,x.s,y.u,y.s))
    os.makedirs('src/layout',exist_ok=True)
    B=al[0].at&~15
    open('src/layout/%s.txt'%P,'w').write(''.join('%x %s %s\n'%(v.at-B,v.u.replace('/','_'),v.s) for v in al))
    n=sum(len(v.b) for v in al);print(P,len(al),'placed',n,'bytes from %x to %x'%(al[0].at,al[-1].at),'holes',al[-1].at-al[0].at-n);print('\n'.join(miss))
for p in sys.argv[1:]:run(p)
