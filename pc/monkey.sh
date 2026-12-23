#!/bin/bash
# monkey.sh <mode> <first seed> <last seed> <blanks>: random keys, four at a time; prints how each ended
cd "$(dirname "$(readlink -f "$0")")/.."; mkdir -p build/mk
one() { local n=$1$2; python3 tools/monkey.py $2 $3 $1 > build/mk/$n.scr; rm -rf build/mk/$n; mkdir build/mk/$n; CARD=build/mk/$n LIM=${LIM:-90} TAIL=1 bash pc/run.sh build/mk/$n.scr build/mk/$n > build/mk/$n.out; echo "$n: $(grep -a -o 'CRASH.*\|HANG\|^result.*' build/mk/$n.txt | tail -1 | cut -c1-120) $(grep -A1 . build/mk/$n.out | sed -n '2,30p' | grep ' at ' | head -4 | tr '\n' ';')"; }
for s in $(seq $2 $3); do one $1 $s $4 & while [ $(jobs -r | wc -l) -ge 4 ]; do sleep .1; done; done; wait
