"""Read guest RAM from the psxrecomp debug server.
ram.py PORT dump OUT.bin            -> whole 2 MB of main RAM
ram.py PORT peek ADDR LEN           -> hex bytes at ADDR
ram.py PORT diff A.bin B.bin [lo hi] -> changed bytes between two dumps (KSEG0 addresses)"""
import json, socket, sys


def cmd(port, obj):
    s = socket.create_connection(('127.0.0.1', port), timeout=120)
    s.sendall((json.dumps(obj) + '\n').encode())
    buf = b''
    while not buf.endswith(b'\n'):
        c = s.recv(1 << 22)
        if not c:
            break
        buf += c
    s.close()
    return json.loads(buf.decode('utf-8', 'replace'))


def read(port, addr, n):
    r = cmd(port, {"id": 1, "cmd": "read_ram", "addr": "0x%08X" % addr, "len": n})
    return bytes.fromhex(r["hex"])


if __name__ == '__main__':
    op = sys.argv[2]
    port = int(sys.argv[1])
    if op == 'dump':
        open(sys.argv[3], 'wb').write(read(port, 0x80000000, 0x200000))
    elif op == 'peek':
        a = int(sys.argv[3], 0)
        print(read(port, a, int(sys.argv[4], 0)).hex(' '))
    elif op == 'diff':
        a = open(sys.argv[3], 'rb').read()
        b = open(sys.argv[4], 'rb').read()
        lo = int(sys.argv[5], 0) & 0x1FFFFF if len(sys.argv) > 5 else 0
        hi = int(sys.argv[6], 0) & 0x1FFFFF if len(sys.argv) > 6 else len(a)
        for i in range(lo, hi):
            if a[i] != b[i]:
                print("0x%08X %02X -> %02X" % (0x80000000 + i, a[i], b[i]))
