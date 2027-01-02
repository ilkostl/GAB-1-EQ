"""Mac only: opens the installed AU in a very small DAW (AuHost.mm) and drags the corner of its window with the real mouse.
usage: au-resize.py AuHost scratch-folder in|out"""
import ctypes, json, pathlib, subprocess, sys, time
host, out, way = sys.argv[1], pathlib.Path(sys.argv[2]), sys.argv[3]
out.mkdir(parents=True, exist_ok=True); state = out / f'state-{way}.json'; state.unlink(missing_ok=True); bad = 0
class Point(ctypes.Structure): _fields_ = [('x', ctypes.c_double), ('y', ctypes.c_double)]
cg = ctypes.CDLL('/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics')
cg.CGEventCreateMouseEvent.restype = ctypes.c_void_p
cg.CGEventCreateMouseEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint32, Point, ctypes.c_uint32]
cg.CGEventPost.argtypes = [ctypes.c_uint32, ctypes.c_void_p]
def mouse(kind, x, y): cg.CGEventPost(0, cg.CGEventCreateMouseEvent(None, {'move': 5, 'down': 1, 'up': 2, 'drag': 6}[kind], Point(x, y), 0)); time.sleep(.03)
def now():
    try: return json.loads(state.read_text())
    except Exception: return None
def ok(good, text):
    global bad; bad += not good; print('ok  ' if good else 'FAIL', f'AU {way}:', text, flush=True)
def picture(n): subprocess.run(['screencapture', '-x', str(out / f'au-{way}-{n}.png')], timeout=20)
def drag(dx, dy):
    s = now(); x, y = s['x'] + s['w'] - 9, s['y'] + s['h'] - 9
    mouse('move', x - 4, y - 4); mouse('move', x, y); time.sleep(.2); mouse('down', x, y)
    for i in range(1, 21): mouse('drag', x + dx * i / 20, y + dy * i / 20)
    time.sleep(.5); mouse('up', x + dx, y + dy); time.sleep(1); return s, now()
p = subprocess.Popen([host, str(state), way])
try:
    for _ in range(100):
        if now() or p.poll() is not None: break
        time.sleep(.3)
    s = now()
    if not s: print(f'NOT DONE AU {way}: no window'); sys.exit(1)
    ok((s['w'], s['h']) == (960, 600), f'opens at {s["w"]:.0f} x {s["h"]:.0f}, screen {s["screen"]}')
    mouse('move', s['x'] + 200, s['y'] - 12); mouse('down', s['x'] + 200, s['y'] - 12); mouse('up', s['x'] + 200, s['y'] - 12)
    for _ in range(8): # until the page is there
        time.sleep(5); a, b = drag(-140, -80)
        if a != b: break
    picture('small'); ok(abs(b['w'] - a['w'] + 140) < 3 and abs(b['h'] - a['h'] + 80) < 3, f'smaller by 140 x 80: {a["w"]:.0f} x {a["h"]:.0f} to {b["w"]:.0f} x {b["h"]:.0f}')
    a, b = drag(90, 60); picture('large'); ok(abs(b['w'] - a['w'] - 90) < 3 and abs(b['h'] - a['h'] - 60) < 3, f'larger by 90 x 60: {a["w"]:.0f} x {a["h"]:.0f} to {b["w"]:.0f} x {b["h"]:.0f}')
finally: p.kill()
sys.exit(bool(bad))
