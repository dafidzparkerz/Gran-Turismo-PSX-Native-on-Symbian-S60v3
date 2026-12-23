# sheet.py out.png [columns] pictures...: one sheet of all pictures
import sys
from PIL import Image,ImageDraw
a=sys.argv[2:];c=4
if a[0].isdigit():c=int(a.pop(0))
ims=[Image.open(f).convert('RGB') for f in a];n=min(c,len(ims));w,h=ims[0].size;r=(len(ims)+n-1)//n
o=Image.new('RGB',(w*n,h*r))
for i,m in enumerate(ims):
    ImageDraw.Draw(m).text((2,2),a[i].split('/')[-1][:-4],fill=(255,0,255));o.paste(m,((i%n)*w,(i//n)*h))
o.save(sys.argv[1])
