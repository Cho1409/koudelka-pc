"""Drive the psxrecomp debug server: act.py OUTPNG STEP [STEP ...]
STEP = BUTTON[:frames] (press, then release and wait 20 frames) | wait:N (seconds) | shot
Buttons: SELECT START UP RIGHT DOWN LEFT L2 R2 L1 R1 TRI CIRCLE CROSS SQUARE. A final screenshot is
always written to OUTPNG (scaled 2x for legibility)."""
import json, socket, sys, time

BITS = dict(SELECT=0, START=3, UP=4, RIGHT=5, DOWN=6, LEFT=7, L2=8, R2=9, L1=10, R1=11,
            TRI=12, CIRCLE=13, CROSS=14, SQUARE=15)


def cmd(obj):
    s = socket.create_connection(('127.0.0.1', 4370), timeout=60)
    s.sendall((json.dumps(obj) + '\n').encode())
    buf = b''
    while not buf.endswith(b'\n'):
        c = s.recv(1 << 20)
        if not c:
            break
        buf += c
    s.close()
    return json.loads(buf.decode('utf-8', 'replace').strip() or '{}')


def frame():
    return cmd({"id": 1, "cmd": "frame"}).get("frame", 0)


def wait_frames(n):
    f0 = frame()
    t0 = time.time()
    while frame() < f0 + n and time.time() - t0 < 30:
        time.sleep(0.02)


out = sys.argv[1]
for step in sys.argv[2:]:
    if step.startswith('wait:'):
        time.sleep(float(step[5:]))
        continue
    if step == 'shot':
        continue
    name, _, n = step.partition(':')
    hold = int(n) if n else 6
    word = 0xFFFF & ~(1 << BITS[name.upper()])
    cmd({"id": 1, "cmd": "set_input", "buttons": word})
    wait_frames(hold)
    cmd({"id": 1, "cmd": "clear_input"})
    wait_frames(20)
path = out.replace('\\', '/')
r = cmd({"id": 1, "cmd": "screenshot", "path": path})
print('frame', frame(), r.get('ok'), r.get('error', ''))
