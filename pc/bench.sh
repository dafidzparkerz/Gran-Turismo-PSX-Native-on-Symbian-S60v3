#!/bin/bash
# bench.sh <name>: the ARM model on two scenes at once (about 80 s): the start grid of an arcade race and the title demo. Since v0.3 demo picture 2622 is the scene that was 2400 before (forced skipping halved the pictures shown)
cd "$(dirname "$(readlink -f "$0")")/.."; mkdir -p build/bench; printf '400 START 6\n9000 end\n' > build/bench/demo.scr
(LIM=170 TOP=${TOP:-26} bash pc/aprof.sh pc/arace.txt build/bench/a 1900 1912 > build/bench/$1.race 2>&1) & (LIM=170 TOP=${TOP:-26} bash pc/aprof.sh build/bench/demo.scr build/bench/d ${D0:-2622} $((${D0:-2622}+12)) > build/bench/$1.demo 2>&1) & wait
paste -d'|' <(cut -c1-86 build/bench/$1.race | expand | awk '{printf "%-88s\n",$0}') <(cut -c1-86 build/bench/$1.demo)
