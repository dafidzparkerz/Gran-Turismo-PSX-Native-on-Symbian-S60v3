# content.py <exe dir> <gtsrc> <out dir>: the graphics inside the programs, checked by hash, as the includes the source names
import sys,os,hashlib
ex,src,out=sys.argv[1:4]
for l in open(src+'/config/gt/assets.tsv'):
    if l[0]=='#':continue
    r=l.rstrip('\n').split('\t')
    if not r[3].endswith('_US'):continue
    d=open(ex+'/'+r[3],'rb').read();a=int(r[4],16)-0x80010000+0x800;b=d[a:a+int(r[5])]
    ok=hashlib.sha256(b).hexdigest()==r[7];print('ok ' if ok else 'BAD',r[0],r[3])
    os.makedirs(os.path.dirname(out+'/'+r[0]),exist_ok=True)
    if r[2].endswith('.s'):open(out+'/'+r[0][:-4]+'.bin','wb').write(b)
    else:open(out+'/'+r[0],'w').write(','.join(map(str,b)))
d=open(ex+'/GTMAIN_US','rb').read();a=0x80091eec-0x80010000+0x800;b=d[a:a+288];assert hashlib.sha256(b).hexdigest().startswith('d02bbaae');open(out+'/content/gtmain_license_tier_icon_tim.inc','w').write(','.join(map(str,b)))
