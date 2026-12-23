"""monkey.py <seed> <blanks> [sim|arc|title]: a script with random keys, for finding crashes"""
import random,sys
r=random.Random(int(sys.argv[1]));end=int(sys.argv[2]);m=sys.argv[3] if len(sys.argv)>3 else 'sim'
print('400 START 6');t=1100
if m=='sim':print('1100 DOWN 6');print('1180 START 6');t=1320
if m=='arc':print('760 START 6');t=900
K=['LEFT','RIGHT','UP','DOWN']*2+['X']*7+['TRI','START' if m!='sim' else 'X','CIR','SQR']
while t<end:
    print(t,r.choice(K),6);t+=r.choice([14,20,30,60])
for x in range(end//12,end,end//12):print(x,'shot')
print(end,'end')
