#!/bin/bash
# build.sh [version]: disc -> C -> Windows program -> Xbox app (xbox/out/bf.msix) and the data files for the USB drive
set -e; cd "$(dirname "$0")"; source tools/env.sh
[ -f bf/src/recomp/gen/recomp_funcs.h ] || bash tools/lift.sh
bash tools/mk.sh; $PY tools/fastgen.py bf/src/recomp/gen fast; bash tools/fastcc.sh; [ -f build/bf_fast.exe ]
bash xbox/link.sh; [ -f xbox/pkg/App.exe ]; bash xbox/pack.sh ${1:-0.2.0.0}
mkdir -p usb/BruteForce; [ -f usb/BruteForce/game.pak ] || $PY xbox/mkpack.py disc usb/BruteForce/game.pak; [ -f usb/BruteForce/speech.pak ] || $PY xbox/mkpack.py disc usb/BruteForce/speech.pak data/ml-sounds/${SPEECH:-en}/
echo "done: copy usb/BruteForce to the USB drive, install xbox/out/bf.msix through the Xbox Device Portal"
