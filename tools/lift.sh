#!/bin/bash
# lift.sh: converts your own disc/default.xbe to C (bf/src/recomp/gen); the result is game code, never share it
source "$(dirname "$0")/../tools/env.sh"; cd "$ROOT"; R=$W
mkdir -p old bf/src/recomp/gen && rm -rf old/gen && cp -rp bf/src/recomp/gen old/gen
$PY bf/xboxrecomp/scripts/recompile.py $R/disc/default.xbe --work-dir $R/bf/.pipeline --project $R/bf --seeds $R/bf/config/seeds.json --hle-symbols $R/bf/config/xdk_symbols.json > lift.log 2>&1 || { tail -20 lift.log; exit 1; }
$PY tools/postgen.py; $PY tools/unopt.py; grep -E 'functions \(|unresolved call|replaced by name|unimplemented' lift.log
# unchanged files keep their old time, so only changed ones are compiled again
for f in bf/src/recomp/gen/*; do o=old/gen/$(basename $f); cmp -s $f $o && touch -r $o $f; done
exit 0
