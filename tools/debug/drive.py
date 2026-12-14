"""Small helpers to drive the game through the debug server (port 4370)."""
import sys, time
sys.path.insert(0, __file__.rsplit('\\', 1)[0].rsplit('/', 1)[0])
from ram import cmd, read

P = 4370
BITS = dict(SELECT=0, START=3, UP=4, RIGHT=5, DOWN=6, LEFT=7, L2=8, R2=9, L1=10, R1=11,
            TRI=12, CIRCLE=13, CROSS=14, SQUARE=15)


def frame():
    return cmd(P, {"id": 1, "cmd": "frame"}).get("frame", 0)


def wait_frames(n):
    f0 = frame(); t0 = time.time()
    while frame() < f0 + n and time.time() - t0 < 120:
        time.sleep(0.02)


def wait_until(f):
    while frame() < f:
        time.sleep(0.05)


def press(name, hold=20, after=20):
    word = 0xFFFF & ~(1 << BITS[name.upper()])
    cmd(P, {"id": 1, "cmd": "set_input", "buttons": word})
    wait_frames(hold)
    cmd(P, {"id": 1, "cmd": "clear_input"})
    wait_frames(after)


def module():
    return int.from_bytes(read(P, 0x800B6DF0, 4), 'little')


def shot(path):
    cmd(P, {"id": 1, "cmd": "screenshot", "path": path.replace('\\', '/')})


def dump(path):
    open(path, 'wb').write(read(P, 0x80000000, 0x200000))
