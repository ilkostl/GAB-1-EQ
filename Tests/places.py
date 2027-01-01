#!/usr/bin/env python3
"""Opens the app at several window sizes, checks that everything is where the page believes it is, clicks and drags a volume fader
with the real mouse, and takes a picture of each size. usage: places.py app scratch-folder [--print]"""
import base64, ctypes, json, os, pathlib, subprocess, sys, time

here = pathlib.Path(__file__).parent
app = pathlib.Path(sys.argv[1]).resolve()
d = pathlib.Path(sys.argv[2]).resolve()
d.mkdir(parents=True, exist_ok=True)
mac = sys.platform == 'darwin'
SIZES = [(760, 500), (900, 620), (1056, 706), (1280, 800), (1440, 860), (1100, 900), (860, 560)]
if os.environ.get('SIZES'): SIZES = [tuple(int(n) for n in x.split('x')) for x in os.environ['SIZES'].split(',')]
VIEWS = {'instruments': ['[data-lay=inst]'], '44 keys': ['[data-kn="44"]'], 'drums': ['[data-lay=drum]'], 'live view': ['#mixbtn'], 'live view, fx + pan': ['[data-lfx="1"]'], 'instruments again': ['[data-lfx=""]', '#mixbtn', '[data-lay=inst]', '[data-kn="88"]']}
WINDOWS = {'EDIT': ['[data-voice="0"]'], 'SETTINGS': ['#setupb'], 'PRESET FILES': ['#kfiles'], 'EQ': ['[data-eq="0"]'], 'ROTARY': ['[data-modo="rot"]'], 'LOOP SUSTAIN': ['[data-modo="hold"]'], 'PAD HOLD': ['[data-modo="pad"]'], 'picture': ['[data-pic="0"]']}
bad = 0


def ok(good, text):
    global bad
    bad += not good
    print('ok    ' if good else 'FAILED', text, flush=True)


count = 0


def do(what, arg=None, wait=40):
    """sends one step to the page and waits for its answer"""
    global count
    count += 1
    (d / 'next.js').write_text((here / 'places.js').read_text().replace('__ID__', str(count)).replace('__DO__', json.dumps(what)).replace('__ARG__', json.dumps(arg)))
    os.replace(d / 'next.js', d / 'run.js')
    end = time.time() + wait
    while time.time() < end and p.poll() is None:
        time.sleep(.1)
        out = d / 'out.txt'
        for l in (out.read_text(encoding='utf8', errors='replace').splitlines() if out.exists() else []):
            if l.startswith(f'@{count} '):
                return json.loads(l.split(' ', 1)[1])
    return {'error': 'no answer to ' + what}


def picture(name):
    f = d / f'size-{name}.png'
    try:
        subprocess.run(['screencapture', '-x', str(f)] if mac else ['import', '-window', 'root', str(f)], timeout=20)
        if mac: subprocess.run(['sips', '-s', 'format', 'jpeg', '-s', 'formatOptions', '70', '-Z', '1600', str(f), '--out', str(f.with_suffix('.jpg'))], timeout=20, capture_output=True)
    except Exception as e:
        print('no picture:', e)


class Point(ctypes.Structure):
    _fields_ = [('x', ctypes.c_double), ('y', ctypes.c_double)]


if mac:
    cg = ctypes.CDLL('/System/Library/Frameworks/ApplicationServices.framework/ApplicationServices')
    cg.CGEventCreateMouseEvent.restype = ctypes.c_void_p
    cg.CGEventCreateMouseEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint32, Point, ctypes.c_uint32]
    cg.CGEventPost.argtypes = [ctypes.c_uint32, ctypes.c_void_p]


def mouse(kind, x, y):
    if mac: cg.CGEventPost(0, cg.CGEventCreateMouseEvent(None, {'move': 5, 'down': 1, 'up': 2, 'drag': 6}[kind], Point(x, y), 0))
    else: subprocess.run(['xdotool', 'mousemove', str(round(x)), str(round(y))] + {'down': ['mousedown', '1'], 'up': ['mouseup', '1']}.get(kind, []))
    time.sleep(.08)


def level(s):
    """-inf for a fader that is all the way down"""
    s = (s or '').replace('\u2212', '-').replace('dB', '').strip()
    try: return float(s)
    except ValueError: return -999.


def rises(v):
    return len(v) == 3 and -60 < level(v[0]) < level(v[1]) < level(v[2]) < 7


p = subprocess.Popen([str(app)], env={**os.environ, 'GAB_SAMPLER_TEST': str(d), 'GAB_SAMPLER_FOLDER': str(d / 'data')})
try:
    time.sleep(8)
    s = do('start')
    ok('error' not in s, f'the page answers: {s}')
    for w, h in SIZES:
        z = do('size', [w, h])
        name = f'{w}x{h}'
        ok(abs(z.get('w', 0) - w) < 4, f'{name}: the window is {z.get("w")} x {z.get("h")}, screen {z.get("screen")}')
        for v, clicks in VIEWS.items():
            e = do('click', clicks).get('error')
            if e: ok(False, f'{name}, {v}: {e}')
            c = do('check')
            ok(c.get('pts', 0) > 1000 and not c['wrong'] and not c['out'], f'{name}, {v}: {c.get("pts")} points, wrong places {c.get("wrong")}, outside their box {c.get("out")} {c.get("error", "")}')
            if v == 'drums' and w in (760, 1280): picture(name + '-drums')
            if v in ('instruments', 'drums', 'live view'):
                m = do('menus')
                ok(m.get('menus') and not m.get('out'), f'{name}, {v}: menus {m.get("menus")} {m.get("out")} {m.get("error", "")}')
        if (w, h) in (SIZES[0], SIZES[4 % len(SIZES)]):
            for v, clicks in WINDOWS.items():
                o = do('open', clicks); c = do('check'); m = do('menus')
                ok(o.get('shown') and not c.get('out') and not m.get('out') and 'error' not in m, f'{name}, window {v}: {o.get("shown")} {c.get("out")} menus {m.get("menus")} {m.get("out")} {o.get("error", "")}{m.get("error", "")}')
                if v in ('EDIT', 'SETTINGS', 'ROTARY'): picture(f'{name}-{v}')
                ok(do('close').get('left') == 0, f'{name}, window {v} closes')
        f = do('fader')
        ok('v' in f and rises(f['v'][1:]), f'{name}: volume fader clicked at 30 %, dragged to 50 and 75 %: {f.get("v", f)}')
        picture(name)
        # the real mouse: first find out where the page is on the screen
        t = do('target')
        if 'a' not in t or not t['a']: ok(False, f'{name}: no fader on the screen'); continue
        # a window in the background gets no mouse moves: a click on its title brings it to the front
        if mac: subprocess.run(['open', str(app.parents[2])], timeout=20); time.sleep(1)
        if mac: mouse('move', 330, 38); mouse('down', 330, 38); mouse('up', 330, 38); time.sleep(.6)
        seen = None
        for gx, gy in ((400, 330), (500, 400), (300, 260)):
            mouse('move', gx - 3, gy); mouse('move', gx, gy); time.sleep(.3)
            m = do('mouse')
            if m.get('at'): seen = (gx - m['at'][0], gy - m['at'][1]); break
        if seen is None: print(f'NOT DONE {name}: no mouse move arrived', 'may post events:' , cg.CGPreflightPostEventAccess() if mac else ''); continue
        a = t['a']; y = (a[1] + a[3]) / 2 + seen[1]; x = lambda q: a[0] + (a[2] - a[0]) * q + seen[0]
        if x(.8) > z['screen'][0]: print(f'NOT DONE {name}: the real mouse; the fader at {round(x(.3))} to {round(x(.75))} is beyond the edge of this screen, {z["screen"][0]} wide'); continue
        got = []
        mouse('move', x(.3), y); mouse('down', x(.3), y); time.sleep(.2); got.append(do('mouse').get('db'))
        for q in (.5, .75):
            mouse('drag', x(q) - 2, y); mouse('drag', x(q), y); time.sleep(.2); got.append(do('mouse').get('db'))
        mouse('up', x(.75), y)
        ok(rises(got), f'{name}: the same with the real mouse: {got}')
        # a menu with the real mouse: MIDI CH of the first instrument, opened, looked at and chosen from
        def press(q, n=0):
            a = do('where', [q, n]).get('a')
            if not a: return
            px, py = (a[0] + a[2]) / 2 + seen[0], (a[1] + a[3]) / 2 + seen[1]
            mouse('move', px - 2, py); mouse('move', px, py); mouse('down', px, py); mouse('up', px, py); time.sleep(.5)
        press('[data-mch="0"]'); o = do('where', ['[data-mch="0"]', 0, 'no'])
        ok(o.get('list'), f'{name}: a real click on MIDI CH opens the dark list {o}')
        if (w, h) in (SIZES[0], SIZES[4 % len(SIZES)]): picture(name + '-menu')
        press('#ownlist .oo', 3); o = do('where', ['[data-mch="0"]', 0, 'no'])
        ok(o.get('value') == '3' and not o.get('list'), f'{name}: a real click on 3 chooses it {o}')
        do('pick0')
    ok(p.poll() is None, 'the app is still running')
finally:
    p.terminate()
    if '--print' in sys.argv: # into the build's log, for whoever cannot download the pictures
        for f in sorted(d.glob('size-*.jpg')):
            b = base64.b64encode(f.read_bytes()).decode()
            for i in range(0, len(b), 4000): print('LOOK', f.stem, b[i:i + 4000])
print(f'{bad} FAILED' if bad else 'all places right')
sys.exit(1 if bad else 0)
