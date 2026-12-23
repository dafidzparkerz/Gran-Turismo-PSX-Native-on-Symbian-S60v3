# unpslz.py in out: unpack a PSLZ PlayStation program (backward LZ77)
import sys,struct
d=open(sys.argv[1],'rb').read();pc=struct.unpack('<I',d[16:20])[0];b=bytearray(d[0x800:]);o=pc-0x1c-0x80010000
w=struct.unpack('<7I',b[o:o+28]);assert w[0]==0x5A4C5350
B=0x80010000;m=bytearray(max(w[2],len(b))+16);m[:len(b)]=b;s=w[3]-B;p=w[1]-B
while s<p:
    f=m[s];s-=1
    for i in range(8):
        if s>=p:break
        if f>>i&1:
            n=m[s]+3;k=m[s-1];s-=2
            if k&128:k=((k&127)<<8|m[s])+1;s-=1
            else:k+=1
            for _ in range(n):m[p]=m[p+k];p-=1
        else:m[p]=m[s];s-=1;p-=1
h=bytearray(d[:0x800]);h[16:20]=struct.pack('<I',w[6]);h[24:32]=struct.pack('<II',B,w[2])
open(sys.argv[2],'wb').write(bytes(h)+m[:w[2]])
