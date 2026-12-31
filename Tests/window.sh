#!/bin/bash
# Works the real window of the standalone app on Linux (Xvfb needed). usage: window.sh app scratch-folder sf2-file
# Without a sound card: a null device in ~/.asoundrc and LD_PRELOAD=realtime.so (see realtime.c)
here=$(cd "$(dirname "$0")" && pwd); app=$1; D=$2; [ -e "$D/data" ] && { echo "use a new folder"; exit 2; }; mkdir -p "$D/sfz" "$D/keys" "$D/copies" "$D/home"; cp "$3" "$D/test.sf2"
export GAB_SAMPLER_TEST=$D GAB_SAMPLER_FOLDER=$D/data XDG_CONFIG_HOME=$D/home DISPLAY=:77 WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1 WEBKIT_DISABLE_COMPOSITING_MODE=1 LIBGL_ALWAYS_SOFTWARE=1
pgrep -f "Xvfb :77" >/dev/null || { Xvfb :77 -screen 0 1400x950x24 >/dev/null 2>&1 & sleep 1; }
python3 - "$D" <<'P'
import wave,math,struct,sys
def w(f,hz,s=2):
    o=wave.open(sys.argv[1]+'/'+f,'wb');o.setnchannels(1);o.setsampwidth(2);o.setframerate(44100);o.writeframes(b''.join(struct.pack('<h',int(16000*math.sin(2*math.pi*hz*i/44100))) for i in range(44100*s)));o.close()
w('a tone.wav',220);w('b tone.wav',330);w('sfz/low.wav',261.6);w('sfz/high.wav',523.2);w('keys/Tone C3.wav',261.6);w('keys/Tone C4.wav',523.2)
open(sys.argv[1]+'/broken.wav','wb').write(b'RIFF not a sound file at all')
open(sys.argv[1]+'/sfz/piano.sfz','w').write('<global> ampeg_release=.4\n<region> sample=low.wav lokey=21 hikey=62 pitch_keycenter=60\n<region> sample=high.wav lokey=63 hikey=108 pitch_keycenter=72\n')
P
start() { "$app" > "$D/app.log" 2>&1 & pid=$!; }
step() { sed "s/STEP/$1/g" "$here/window.js" > "$D/next.js"; mv "$D/next.js" "$D/run.js"; for i in $(seq 150); do sleep .5; grep -q "END $1" "$D/out.txt" 2>/dev/null && break; kill -0 $pid 2>/dev/null || { echo "FAILED the app stopped" >> "$D/out.txt"; break; }; done; import -window root "$D/step$1.png" 2>/dev/null; }
start; step 1; echo "location.reload()" > "$D/run.js"; sleep 3; step 2; kill -TERM $pid; for i in 1 2 3 4 5 6 7 8; do kill -0 $pid 2>/dev/null && sleep .5; done; kill -9 $pid 2>/dev/null
start; step 3; kill -TERM $pid; sleep 1; kill -9 $pid 2>/dev/null; cat "$D/out.txt"; ! grep -q FAILED "$D/out.txt"
