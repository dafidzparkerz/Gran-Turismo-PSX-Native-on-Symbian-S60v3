#!/bin/bash
# und.sh: names the programs still lack, less those in src/*.c
N=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin; for p in BOOT GTOS GTMENU GTMAIN GTEND; do $N/ld.lld -r -m elf_i386 -o build/pc/$p.o $(ls build/pc/$p/*.o) 2>&1 | head -8 & done; wait
for p in BOOT GTOS GTMENU GTMAIN GTEND; do $N/llvm-nm -u build/pc/$p.o | awk '{print $2}'; done | sort -u > build/und.txt; echo $(cat build/und.txt)
