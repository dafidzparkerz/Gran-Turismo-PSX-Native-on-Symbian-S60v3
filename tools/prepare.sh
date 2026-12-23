#!/bin/bash
# prepare.sh <disc.bin>: takes what the build needs out of your own disc image (Gran Turismo, SCUS-94194, US v1.0, 2352 byte sectors): the five programs, unpacked into build/exe, and the pictures inside them, into build/gen.
# Everything goes to build/, which is never committed. ../gtsrc must be a clone of github.com/virtualonno/turismo
set -e; IMG=$(readlink -f "$1"); cd "$(dirname "$(readlink -f "$0")")/.."; [ -f "$IMG" ] || { echo "usage: tools/prepare.sh <disc.bin>"; exit 1; }; [ -f ../gtsrc/config/gt/assets.tsv ] || { echo "../gtsrc is missing: git clone https://github.com/virtualonno/turismo ../gtsrc"; exit 1; }
mkdir -p build/disc build/exe build/gen; ONLY='SCUS_941.94 GTOS.EXE GTMENU.EXE GTMAIN.EXE GTEND.EXE' python3 -I tools/iso.py "$IMG" build/disc > build/disc.txt
for p in BOOT:SCUS_941.94 GTOS:GTOS.EXE GTMENU:GTMENU.EXE GTMAIN:GTMAIN.EXE GTEND:GTEND.EXE; do python3 -I tools/unpslz.py build/disc/${p#*:} build/exe/${p%%:*}_US; done
python3 -I tools/content.py build/exe ../gtsrc build/gen > build/content.txt; if grep BAD build/content.txt; then echo "this disc is not the US version 1.0"; exit 1; fi; echo "$(grep -c '^ok' build/content.txt) pictures taken from the programs"
