#!/bin/bash
# builds the test program build/gtpc (static 32 bit Linux, NDK compiler)
cd "$(dirname "$(readlink -f "$0")")/.."; set -e; N=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin; A="BOOT GTOS GTMENU GTMAIN GTEND"
python3 tools/build.py pc | tail -${TAIL:-60}; [ ${PIPESTATUS[0]} = 0 ]; bash tools/link.sh pc $A; mkdir -p build/pc/hle
CC="$N/i686-linux-android21-clang -w -O1 -g -fno-pic -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv -fsigned-char -Wno-int-conversion -Wno-incompatible-function-pointer-types -Isrc"
p=; for f in hle gte gpu spu mdec; do [ build/pc/hle/$f.o -nt src/$f.c ] && [ build/pc/hle/$f.o -nt src/gte.h ] && [ build/pc/hle/$f.o -nt src/plat_api.h ] || $CC -std=gnu99 -ffreestanding -fno-builtin -nostdinc -Isrc/shim $XH -c src/$f.c -o build/pc/hle/$f.o & p="$p $!"; done; for i in $p; do wait $i; done
$CC -c pc/main.c -o build/pc/hle/main.o
$N/i686-linux-android21-clang -static $(for x in $A; do echo build/pc/$x.o; done) build/pc/hle/*.o -o build/gtpc
