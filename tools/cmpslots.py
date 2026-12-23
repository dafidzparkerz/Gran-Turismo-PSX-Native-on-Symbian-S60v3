# cmpslots.py [car]: first difference between our car records (build/ref/ours.bin) and the original's (build/ref/o/track.bin)
import re,sys,struct
S=3380;N=6*S
F=[]                                   # leaf fields: offset, name, format
path=[]
sz={'int':4,'unsigned int':4,'short':2,'unsigned short':2,'char':1,'signed char':1,'unsigned char':1}
fm={'int':'i','unsigned int':'I','short':'h','unsigned short':'H','char':'b','signed char':'b','unsigned char':'B'}
def leaf():
    for l in open('build/ref/slot.txt'):
        m=re.match(r'\s*(\d+) \|( +)(.*)$',l)
        if not m:continue
        d=len(m[2])//2;o=int(m[1]);x=m[3];path[d-1:]=[x.split()[-1]]
        t=re.match(r'((?:un)?(?:signed )?\w+)((?:\[\d+\])*) (\w+)$',x)
        if not t or t[1] not in sz:continue
        n=1
        for k in re.findall(r'\d+',t[2]):n*=int(k)
        for i in range(n):F.append((o+i*sz[t[1]],'.'.join(path[1:])+('[%d]'%i if n>1 else ''),'<'+fm[t[1]]))
leaf()
a=open('build/ref/ours.bin','rb').read();b=open('build/ref/o/track.bin','rb').read()
A=[a[i:i+N] for i in range(0,len(a)-N+1,N)];B=[b[i+4:i+4+N] for i in range(0,len(b)-N-3,N+4)]
pos=lambda r,c:r[c*S+40+60:c*S+40+72]
def ptr(y,o,c):w=struct.unpack_from('<I',y,c*S+(o&~3))[0];return 0x80010000<=w<0x80200000
def d(x,y,c):return [(n,struct.unpack_from(f,x,c*S+o)[0],struct.unpack_from(f,y,c*S+o)[0]) for o,n,f in F if 40<=o<2024 and not ptr(y,o,c) and struct.unpack_from(f,x,c*S+o)[0]!=struct.unpack_from(f,y,c*S+o)[0]]
print(len(A),'ours',len(B),'theirs')
j=0
if __name__=='__main__':
    c=int(sys.argv[1]) if len(sys.argv)>1 else 0
    last=None
    for i,x in enumerate(A):
        best=min(range(j,min(j+(400 if i==0 else 6),len(B))),key=lambda k:len(d(x,B[k],c)))
        D=d(x,B[best],c)
        if i<3 or D!=last and i%1==0 and len(D)>0:print(i,best,len(D),D[:14 if len(sys.argv)<3 else 99])
        last=D
        j=best
        if len(D)>40 or i>int(sys.argv[2] if len(sys.argv)>2 else 200):break
