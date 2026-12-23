import sys,os,struct
f=open(sys.argv[1],'rb');out=sys.argv[2] if len(sys.argv)>2 else None
def sec(n,c=1):
    f.seek(n*2352);d=f.read(c*2352);return b''.join(d[i*2352+24:i*2352+24+2048] for i in range(c))
def walk(lba,size,p):
    d=sec(lba,(size+2047)//2048);i=0
    while i<len(d):
        l=d[i]
        if l==0:i=(i//2048+1)*2048;continue
        e=d[i:i+l];i+=l;L=struct.unpack('<I',e[2:6])[0];S=struct.unpack('<I',e[10:14])[0];n=e[33:33+e[32]]
        if n in(b'\0',b'\1'):continue
        n=n.decode().split(';')[0];su=33+e[32]+(1-e[32]%2);xa=e[su:su+14]
        f.seek(L*2352+16);sh=f.read(8)
        print(p+n,L,S,'DIR' if e[25]&2 else '',xa.hex(),sh.hex())
        if e[25]&2:walk(L,S,p+n+'/')
        elif out:
            os.makedirs(os.path.dirname(out+'/'+p+n) or '.',exist_ok=True)
            if S<200<<20 and (not os.environ.get('ONLY') or n in os.environ['ONLY'].split()):open(out+'/'+p+n,'wb').write(sec(L,(S+2047)//2048)[:S])
r=sec(16);walk(struct.unpack('<I',r[158:162])[0],struct.unpack('<I',r[166:170])[0],'')
