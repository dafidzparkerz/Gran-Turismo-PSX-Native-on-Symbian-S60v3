#!/bin/bash
# run.sh <script> <out dir> : 55 s limit
cd "$(dirname "$(readlink -f "$0")")/.."; timeout -k 2 ${LIM:-20} unshare -Urpf --kill-child build/gtpc "${DISC:-../Gran Turismo (v1.0).bin}" $1 $2 > $2.txt 2>&1; tail -${TAIL:-25} $2.txt | cut -c1-300
B=$(grep -a '^BT' $2.txt | tail -1 | cut -c4-); [ -z "$B" ] || ~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-symbolizer -e build/gtpc -f -s -p $(for a in $B; do echo 0x$a; done) | head -20
