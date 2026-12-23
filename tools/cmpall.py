# all six cars, lined up by the first one
import sys;sys.path.insert(0,'tools');sys.argv=sys.argv[:1]
from cmpslots import *
j=0;bad=0;P=40+60
for i,x in enumerate(A):
    k=next((k for k in range(j,min(j+(400 if i==0 else 12),len(B))) if all(x[c*S+P:c*S+P+12]==B[k][c*S+P:c*S+P+12] for c in range(6)) and not any(d(x,B[k],c) for c in range(6))),None)
    if k is None:
        k=min(range(j,min(j+12,len(B))),key=lambda k:sum(len(d(x,B[k],c)) for c in range(6)),default=None)
        if k is None:break
        print('tick',i,'frame',k,[(c,d(x,B[k],c)[:4]) for c in range(6) if d(x,B[k],c)]);bad+=1
        if bad>4:break
    j=k
print('compared',i+1,'ticks,',bad,'different')
