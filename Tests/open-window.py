#!/usr/bin/env python3
"""Starts the app, lets window.js work its window (step 4) and takes pictures of it. For machines without a sound card.
usage: open-window.py app scratch-folder"""
import base64, math, os, pathlib, struct, subprocess, sys, time, wave

here = pathlib.Path(__file__).parent
app = pathlib.Path(sys.argv[1]).resolve()
d = pathlib.Path(sys.argv[2]).resolve()
d.mkdir(parents=True, exist_ok=True)


def tone(name, hz):
    with wave.open(str(d / name), 'wb') as o:
        o.setnchannels(1); o.setsampwidth(2); o.setframerate(44100)
        o.writeframes(b''.join(struct.pack('<h', int(16000 * math.sin(2 * math.pi * hz * i / 44100))) for i in range(44100)))


def soundfont():
    """a very small one: a sine wave, three instruments"""
    def chunk(t, b): return t + struct.pack('<I', len(b)) + b + b'\0' * (len(b) & 1)
    def group(t, *c): return chunk(b'LIST', t + b''.join(c))
    def name(s): return s.encode().ljust(20, b'\0')
    n = 22050
    pcm = b''.join(struct.pack('<h', int(12000 * math.sin(2 * math.pi * 441 * i / 44100))) for i in range(n)) + b'\0' * 92
    names = ['Lead', 'Piano', 'Kit']
    phdr = b''.join(name(s) + struct.pack('<HHHIII', i, 0, i, 0, 0, 0) for i, s in enumerate(names)) + name('EOP') + struct.pack('<HHHIII', 0, 0, 3, 0, 0, 0)
    inst = b''.join(name(s) + struct.pack('<H', i) for i, s in enumerate(names)) + name('EOI') + struct.pack('<H', 3)
    bag = b''.join(struct.pack('<HH', i, 0) for i in range(4))
    pgen = b''.join(struct.pack('<HH', 41, i) for i in range(3)) + bytes(4)
    igen = struct.pack('<HH', 53, 0) * 3 + bytes(4)
    shdr = name('Tone') + struct.pack('<IIIIIBbHH', 0, n, 100, n - 100, 44100, 69, 0, 0, 1) + name('EOS') + bytes(26)
    body = (b'sfbk' + group(b'INFO', chunk(b'ifil', struct.pack('<HH', 2, 4)), chunk(b'INAM', b'Test\0\0')) + group(b'sdta', chunk(b'smpl', pcm))
            + group(b'pdta', chunk(b'phdr', phdr), chunk(b'pbag', bag), chunk(b'pmod', bytes(10)), chunk(b'pgen', pgen), chunk(b'inst', inst),
                    chunk(b'ibag', bag), chunk(b'imod', bytes(10)), chunk(b'igen', igen), chunk(b'shdr', shdr)))
    return b'RIFF' + struct.pack('<I', len(body)) + body


SHOT = """Add-Type -AssemblyName System.Windows.Forms,System.Drawing
$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$i = New-Object System.Drawing.Bitmap $b.Width, $b.Height
[System.Drawing.Graphics]::FromImage($i).CopyFromScreen(0, 0, 0, 0, $i.Size)
$i.Save($env:PICTURE)"""


def picture(n):
    f = str(d / f'picture-{n}.png')
    try:
        if sys.platform == 'darwin': subprocess.run(['screencapture', '-x', f], timeout=20)
        elif sys.platform == 'win32': subprocess.run(['powershell', '-NoProfile', '-Command', SHOT], timeout=60, env={**os.environ, 'PICTURE': f})
        else: subprocess.run(['import', '-window', 'root', f], timeout=20)
    except Exception as e:
        print('no picture:', e)


tone('a tone.wav', 220)
tone('b tone.wav', 330)
(d / 'test.sf2').write_bytes(soundfont())
p = subprocess.Popen([str(app)], env={**os.environ, 'GAB_SAMPLER_TEST': str(d), 'GAB_SAMPLER_FOLDER': str(d / 'data')})
time.sleep(8)
picture(1)
(d / 'next.js').write_text((here / 'window.js').read_text().replace('STEP', '4'))
os.replace(d / 'next.js', d / 'run.js')
text = ''
for i in range(180):
    time.sleep(.5)
    out = d / 'out.txt'
    text = out.read_text(encoding='utf8', errors='replace') if out.exists() else ''
    if 'END 4' in text or p.poll() is not None: break
picture(2)
alive = p.poll() is None
p.terminate()
sys.stdout.buffer.write(text.encode())
sys.stdout.flush()
f = d / 'picture-2.png'
if '--print' in sys.argv and f.exists(): # into the build's log, for whoever cannot download the pictures
    b = base64.b64encode(f.read_bytes()).decode()
    for i in range(0, len(b), 4000): print('PICTURE', b[i:i + 4000])
if not alive: print('the app stopped:', p.returncode)
sys.exit(0 if alive and 'all fine, END 4' in text else 1)
