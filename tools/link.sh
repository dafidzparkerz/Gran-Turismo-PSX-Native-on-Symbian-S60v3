#!/bin/bash
# link.sh pc|arm PROG...: build/<tgt>/<PROG>/*.o -> build/<tgt>/<PROG>.o, one object with only main, crt_runtime_init and the borders of its variables visible
cd "$(dirname "$(readlink -f "$0")")/.."; T=$1; shift; N=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
if [ $T = arm ]; then . ~/symbian/env.sh; LD=arm-none-symbianelf-ld; else LD="ld -m elf_i386"; fi
one() { local P=$1 O=build/$T/$1.o; if [ -f $O ] && [ $O -nt src/prog.ld ] && [ $O -nt tools/link.sh ] && { [ ! -f src/layout/$P.txt ] || [ $O -nt src/layout/$P.txt ]; } && [ -z "$(find build/$T/$P -name '*.o' -newer $O | head -1)" ]; then return 0; fi
 { [ -f src/layout/$P.txt ] && sed 's/^\([0-9a-f]*\) \([^ ]*\) \(.*\)$/. = 0x\1; build\/'$T'\/'$P'\/\2.o(\3)/' src/layout/$P.txt; } > build/$T/$P.lay; sed -e "/@LAYOUT@/{r build/$T/$P.lay
d}" src/prog.ld | sed "s/@P@/$P/g" > build/$T/$P.ld; $LD -r -d -T build/$T/$P.ld -o $O.t $(ls build/$T/$P/*.o) || return 1
 local R="--redefine-sym main=${P}_main --redefine-sym crt_runtime_init=${P}_crt_runtime_init"; for s in abs close open read write lseek erase format rename firstfile printf strcmp strcpy strlen strncmp strstr tolower; do R="$R --redefine-sym $s=hle_$s"; done
 $N/llvm-objcopy $R $O.t $O.u && $N/llvm-objcopy --keep-global-symbol=${P}_main --keep-global-symbol=${P}_crt_runtime_init --keep-global-symbol=${P}_data0 --keep-global-symbol=${P}_data1 --keep-global-symbol=${P}_bss0 --keep-global-symbol=${P}_bss1 $O.u $O; rm -f $O.t $O.u; python3 -I tools/secalign.py $O; }
p=; for x in "$@"; do one $x & p="$p $!"; done; for i in $p; do wait $i || exit 1; done
