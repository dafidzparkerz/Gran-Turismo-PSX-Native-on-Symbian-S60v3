#!/usr/bin/env python3
# build.py pc|arm [program ...]: the game's five programs, each linked into one object build/<target>/<PROG>.o
import sys,os,re,subprocess,hashlib,shutil
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/..');sys.path.insert(0,'tools')
import asmc,patches,mips
NDK=os.path.expanduser('~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/')
PROGS={'BOOT':('BOOT.LNK',''),'GTOS':('GTOS_US.LNK','-DPROGRAM_GTOS'),'GTMENU':('GTMENU_US.LNK',''),'GTMAIN':('GTMAIN_US.LNK',''),'GTEND':('GTEND_US.LNK','-DPROGRAM_GTEND')}
S='../gtsrc/';G='build/gsrc/'
def wr(p,t):
    if os.path.exists(p) and open(p,encoding='latin1').read()==t:return
    os.makedirs(os.path.dirname(p),exist_ok=True);open(p,'w',encoding='latin1').write(t)
def sources():
    used=set()
    for r in('src','include'):
        for d,_,fs in os.walk(S+r):
            if '/src/lib' in d:continue
            for f in fs:
                if not f.endswith(('.c','.h','.inc')):continue
                p=d+'/'+f;q=p[len(S):];t=patches.apply(q,open(p,encoding='latin1').read(),used);wr(G+q,t)
    miss=set(patches.P)-used
    if miss:raise SystemExit('patches for nothing: %s'%miss)
def units(p):
    u=[x.replace('\\','/')[:-4] for x in re.findall(r'include\s+"([^"]+\.obj)"',open(S+'config/gt/'+PROGS[p][0]).read())]
    r=[]
    for x in u:
        if x.startswith('lib/') or x in patches.SKIP:continue
        if not os.path.exists(S+'src/'+x+'.c'):
            s=open(S+'src/'+x+'.s',encoding='latin1').read();wr(G+'src/'+x+'.c',mips.data(s) if re.search(r'(?m)^\s+section\s',s) else mips.code(s))
        r.append(x)
    return r
def flags(tgt):
    c='-std=gnu89 -fno-zero-initialized-in-bss -fdata-sections -fkeep-persistent-storage-variables -fms-extensions -fsigned-char -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fno-builtin -fcommon -ffreestanding -w -Wno-int-conversion -Wno-incompatible-function-pointer-types -Wno-implicit-function-declaration -Wno-implicit-int -Wno-return-mismatch -ferror-limit=8 '
    if tgt=='pc':return [NDK+'i686-linux-android21-clang']+(c+'-O1 -g -fno-pic -fno-stack-protector -fno-omit-frame-pointer -mno-sse').split()+os.environ.get('XF','').split()
    return [NDK+'clang']+(c+'--target=armv6-none-eabi -mcpu=arm1136jf-s -marm -mfloat-abi=soft -mno-unaligned-access -fomit-frame-pointer -fno-vectorize -fno-slp-vectorize -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-addrsig -fno-ident -DPHONE -mno-global-merge -O2').split()
def unalign(o):                                     # variables lie where the original has them: no extra alignment for big arrays
    import struct
    d=bytearray(open(o,'rb').read());so,=struct.unpack_from('<I',d,32);n,=struct.unpack_from('<H',d,48);sx,=struct.unpack_from('<H',d,50);st,=struct.unpack_from('<I',d,so+40*sx+16)
    for i in range(n):
        a,=struct.unpack_from('<I',d,so+40*i);k,=struct.unpack_from('<I',d,so+40*i+32)
        if d[st+a:st+a+5]==b'.data' and k>4:struct.pack_into('<I',d,so+40*i+32,4)
    open(o,'wb').write(d)
COMMON=['src/gte.h','src/gteops.h','src/spad.h','tools/asmc.py','tools/build.py']
def one(a):
    tgt,p,u=a;o='build/%s/%s/%s.o'%(tgt,p,u.replace('/','_'));os.makedirs(os.path.dirname(o),exist_ok=True);src=G+'src/'+u+'.c';F=[x for x in flags(tgt) if not('_bss' in u and x=='-fno-zero-initialized-in-bss')]
    inc=['-nostdinc','-Isrc/shim','-I'+G+'include','-I'+G+'src','-I'+G+'src/'+p,'-I'+G,'-Ibuild/gen','-DVERSION_US','-DVERSION_WEST']+([PROGS[p][1]] if PROGS[p][1] else [])
    try:                                            # nothing it was made from is newer: done
        m=os.stat(o+'.h').st_mtime
        if os.path.exists(o) and all(os.stat(x).st_mtime<=m for x in open(o+'.d').read().replace('\\\n',' ').split(':',1)[1].split()+COMMON):return None
    except(OSError,IndexError):pass
    e=subprocess.run(F+inc+['-MD','-MF',o+'.d','-MT','x','-E',src],capture_output=True,text=True,encoding='latin1')
    if e.returncode:return (p,u,e.stderr)
    try:t=asmc.run(e.stdout,u)
    except SystemExit as x:return (p,u,'asmc: %s'%x)
    t='#include "gte.h"\n#line 1 "%s"\n'%src+t;h=hashlib.md5((t+' '.join(F)+open('src/gte.h').read()+open('src/gteops.h').read()+open('src/spad.h').read()).encode('latin1')).hexdigest()
    if os.path.exists(o) and os.path.exists(o+'.h') and open(o+'.h').read()==h:os.utime(o+'.h');return None
    i=o[:-2]+'.i.c';open(i,'w',encoding='latin1').write(t)
    e=subprocess.run(F+['-Isrc','-c',i,'-o',o],capture_output=True,text=True,encoding='latin1')
    if e.returncode:
        if os.path.exists(o+'.h'):os.remove(o+'.h')
        return (p,u,e.stderr)
    unalign(o)
    if tgt=='arm':subprocess.run([sys.executable,'-I','tools/armfix.py',o],check=True)
    open(o+'.h','w').write(h);return None
if __name__=='__main__':
    tgt=sys.argv[1];ps=sys.argv[2:] or list(PROGS);sources();js=[];bad=0
    for p in ps:
        js+=[(tgt,p,u) for u in units(p)]
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        for r in ex.map(one,js):
            if r:
                bad+=1
                if bad<=int(os.environ.get('MAXE','40')):print('==',r[0],r[1]);print('\n'.join(l for l in r[2].split('\n') if 'error' in l or 'asmc' in l)[:900])
    if asmc.UN:print('unknown asm:\n '+'\n '.join(sorted(asmc.UN)))
    print(len(js)-bad,'ok,',bad,'failed')
    if bad:sys.exit(1)
