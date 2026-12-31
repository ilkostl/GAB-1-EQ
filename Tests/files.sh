#!/bin/bash
# Preset and backup files with missing samples (all), or scenes, pads and the setup window (live), in the real window.
# usage: files.sh app new-folder all|live. Sound card as for window.sh. Each run writes to a folder of its own, so they can run side by side.
here=$(cd "$(dirname "$0")" && pwd); app=$1; D=$2; what=$3
[ -e "$D/keys" ] && { echo "use a new folder"; exit 2; }
mkdir -p "$D/sfz" "$D/keys" "$D/copies" "$D/moved/deep"
export GAB_SAMPLER_TEST=$D DISPLAY=:77 WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1 WEBKIT_DISABLE_COMPOSITING_MODE=1 LIBGL_ALWAYS_SOFTWARE=1
python3 "$here/files.py" "$D"
start() { export GAB_SAMPLER_FOLDER=$D/data$1 XDG_CONFIG_HOME=$D/home$1; mkdir -p "$XDG_CONFIG_HOME"; "$app" > "$D/app.log" 2>&1 & pid=$!; }
step() {
  sed "s/STEP/$1/g" "$here/window.js" > "$D/next.js"; mv "$D/next.js" "$D/run.js"
  for i in $(seq 100); do
    sleep .5
    grep -q "END $1" "$D/out.txt" 2>/dev/null && break
    kill -0 $pid 2>/dev/null || { echo "FAILED the app stopped in $1" >> "$D/out.txt"; break; }
  done
}
stop() { kill -TERM $pid; sleep 1; kill -9 $pid 2>/dev/null; }
if [ "$what" = live ]; then
  start 9; step 9; echo "location.reload()" > "$D/run.js"; sleep 3; step 10; stop
else
  start 5; step 5; stop
  # the samples are somewhere else now, under other names
  mv "$D/sfz/low.wav" "$D/moved/deep/one.wav"; mv "$D/sfz/high.wav" "$D/moved/two.wav"
  for i in 6 7 8; do start $i; step $i; stop; done
fi
cat "$D/out.txt"
! grep -q FAILED "$D/out.txt"
