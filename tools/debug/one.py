"""Send one command to the psxrecomp debug server: one.py PORT CMD [key=value ...] (ints auto-converted)."""
import json, socket, sys

port = int(sys.argv[1])
obj = {"id": 1, "cmd": sys.argv[2]}
for kv in sys.argv[3:]:
    k, v = kv.split('=', 1)
    try:
        obj[k] = int(v, 0)
    except ValueError:
        obj[k] = v
s = socket.create_connection(('127.0.0.1', port), timeout=60)
s.sendall((json.dumps(obj) + '\n').encode())
buf = b''
while not buf.endswith(b'\n'):
    chunk = s.recv(1 << 20)
    if not chunk:
        break
    buf += chunk
s.close()
print(buf.decode('utf-8', 'replace')[:6000])
