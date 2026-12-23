#!/bin/bash
# the phone's code: build/arm/core/*.o + programs, build/arm/port.elf + build/arun for the emulator
cd "$(dirname "$(readlink -f "$0")")/.."; O=build/arm/core; mkdir -p $O; C=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
TAIL=20 python3 tools/build.py arm || exit 1; . ~/symbian/env.sh
P="BOOT GTOS GTMENU GTMAIN GTEND"; bash tools/link.sh arm $P 2>&1 | grep -v "size of symbol"
cc1() { $C/clang --target=armv6-none-eabi -mcpu=arm1136jf-s -marm -mfloat-abi=soft -mno-unaligned-access -ffreestanding -fsigned-char -fno-strict-aliasing -fwrapv -fomit-frame-pointer -fno-vectorize -fno-slp-vectorize -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-addrsig -fno-ident -std=gnu99 -DPHONE -w -DPHONEMEM -O2 -nostdinc -Isrc/shim -Isrc -fno-builtin -c $1 -o $2.t && $C/llvm-objcopy -R .ARM.exidx -R .rel.ARM.exidx -R .ARM.attributes -R .note.GNU-stack -R .comment $2.t $2 && python3 -I tools/armfix.py $2 && rm $2.t; }
for f in src/*.c pc/stub.c; do b=$O/$(basename $f .c).o; [ -n "$(find $f src/*.h tools/armfix.py pc/arm.sh -newer $b 2>/dev/null)" ] || [ ! -f $b ] && { cc1 $f $b || rm -f $b; } & done; wait
D=~/tools/recomp-venv/lib/python3.10/site-packages/unicorn; [ build/arun -nt pc/run.c ] || gcc -O2 -w -I$D/include pc/run.c -o build/arun $D/lib/libunicorn.so.2 -Wl,-rpath,$D/lib || exit 1
arm-none-symbianelf-ld -Ttext 0x10010000 -e t_main --no-undefined -o build/arm/port.elf $O/*.o $(for p in $P; do echo build/arm/$p.o; done) $(arm-none-symbianelf-gcc -print-libgcc-file-name) && arm-none-symbianelf-size build/arm/port.elf
