"""The samples files.sh works with. usage: files.py folder"""
import math,struct,sys,wave
def w(f,hz,s=2):
    o=wave.open(sys.argv[1]+'/'+f,'wb');o.setnchannels(1);o.setsampwidth(2);o.setframerate(44100)
    o.writeframes(b''.join(struct.pack('<h',int(16000*math.sin(2*math.pi*hz*i/44100))) for i in range(44100*s)));o.close()
w('b tone.wav',330);w('sfz/low.wav',261.6);w('sfz/high.wav',523.2);w('keys/Tone C3.wav',262.6);w('keys/Tone C4.wav',524.2)
open(sys.argv[1]+'/sfz/piano.sfz','w').write('<global> ampeg_release=.4\n<region> sample=low.wav lokey=21 hikey=62 pitch_keycenter=60\n<region> sample=high.wav lokey=63 hikey=108 pitch_keycenter=72\n')
