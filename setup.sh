#!/bin/bash
# setup.sh <your Brute Force (USA) .iso>: fetches the open base, adds our changes, unpacks your own disc
set -e; source "$(dirname "$0")/tools/env.sh"; cd "$ROOT"; ISO="$1"; [ -f "$ISO" ] || { echo "usage: bash setup.sh <your Brute Force .iso>"; exit 1; }; ISO="$(cygpath -m "$(realpath "$ISO")")"
BASE=https://github.com/danfreitas97/turok-evolution-recomp; REV=3e5425b5f3b53b181d990db5a7b2309e28ec339d   # carries the xboxrecomp toolkit this port was made with
if [ ! -f bf/xboxrecomp/.patched ]; then
	[ -d base/.git ] || { mkdir -p base; git -C base init -q; git -C base remote add origin $BASE; }
	git -C base config core.autocrlf false; git -C base fetch -q --depth 1 origin $REV; git -C base checkout -q -f FETCH_HEAD; git -C base submodule update -q --init --recursive --depth 1
	mkdir -p bf; rm -rf "$ROOT/bf/xboxrecomp"; cp -r base/xboxrecomp bf/xboxrecomp; git -c core.autocrlf=false apply -p3 --whitespace=nowarn --directory=bf/xboxrecomp port/xboxrecomp.patch; touch bf/xboxrecomp/.patched
fi
mkdir -p bf/src bf/config; cp -u port/CMakeLists.txt bf/; cp -u port/src/*.c bf/src/; cp -u port/config/*.json bf/config/
$PY -m pip install -q -r tools/requirements.txt
[ -f disc/default.xbe ] || (cd bf/xboxrecomp && $PY -m tools.xiso unpack "$ISO" -o "$W/disc")
$PY - <<'P'
import hashlib
h = hashlib.sha256(open('disc/default.xbe', 'rb').read()).hexdigest()
print('default.xbe', h); assert h.startswith('25b1389b') and h.endswith('292e16'), 'this is not the USA version of the disc: only that one works'
P
echo "ready: now run  bash build.sh"
