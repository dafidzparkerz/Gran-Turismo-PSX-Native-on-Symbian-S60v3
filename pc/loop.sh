#!/bin/bash
# loop.sh <script> <columns>: build, run, sheet build/x.png
cd "$(dirname "$(readlink -f "$0")")/.."; bash pc/mk.sh 2>&1 | grep -v "warning: size\|^1357 ok" | cut -c1-260 | head -20; rm -f build/o1/*; bash pc/run.sh $1 build/o1; python3 tools/sheet.py build/x.png ${2:-4} build/o1/*.ppm
