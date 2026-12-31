#!/bin/sh
# Compares the C++ engine with the web app's engine. usage: run.sh web/src web/test parity-program scratch-folder [seeds]
set -e
here=$(cd "$(dirname "$0")" && pwd); web=$1; tests=$2; prog=$3; out=$4; seeds=${5:-8}
list="engine.test sfz.test v20engine v21engine v22engine v23engine v24engine v26engine v27engine v29engine v30engine"
for t in $list; do (cd "$tests" && OUT=$out/$t node -r "$here/record.js" $t.js > "$out/$t.log" 2>&1 || tail -3 "$out/$t.log") & done
seq 1 "$seeds" | xargs -P3 -I{} sh -c "WEB=$web SEED={}77 OUT=$out/f{} node -r $here/record.js $here/fuzz.js"
wait
(for t in $list; do echo $t; done; seq 1 "$seeds" | sed 's/^/f/') | (cd "$out" && xargs -P4 -n1 "$prog")
