#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${BUILD_DIR:-$ROOT/build}"
ENGINE="$BUILD/lwe-engine"
TMP="$(mktemp -d)"
PID=""
cleanup() {
  set +e
  if [[ -n "${PID}" ]]; then kill "$PID" 2>/dev/null || true; wait "$PID" 2>/dev/null || true; fi
  rm -rf "$TMP"
}
trap cleanup EXIT

if [[ ! -x "$ENGINE" ]]; then
  echo "missing $ENGINE (build first: cmake --build build --target lwe-engine)" >&2
  exit 1
fi

export XDG_RUNTIME_DIR="$TMP/runtime"
mkdir -p "$XDG_RUNTIME_DIR"

PNG="$TMP/test.png"
python3 - "$PNG" <<'PY'
import struct,zlib,sys
path=sys.argv[1]
w=h=64
raw=b''
for y in range(h):
    raw += b'\x00'
    for x in range(w):
        raw += bytes([255,0,0])
def chunk(t,d):
    c=struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d)&0xffffffff)
    return c
open(path,'wb').write(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(raw,9))+chunk(b'IEND',b''))
PY

QT_QPA_PLATFORM=offscreen "$ENGINE" --window --width 320 --height 180 "$PNG" >"$TMP/engine.log" 2>&1 &
PID=$!
for i in $(seq 1 30); do
  kill -0 "$PID" 2>/dev/null || break
  [[ -S "$XDG_RUNTIME_DIR/linux-wallpaperengine/window.sock" ]] && break
  sleep 0.2
done

SOCK="$XDG_RUNTIME_DIR/linux-wallpaperengine/window.sock"
if [[ ! -S "$SOCK" ]]; then
  echo "control socket not found at $SOCK" >&2
  echo "--- engine log ---" >&2
  tail -n 50 "$TMP/engine.log" >&2 || true
  exit 1
fi

python3 - "$SOCK" <<'PY'
import socket, sys
s=socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.sendall(b'{"cmd":"ping"}\n')
data=s.recv(1024)
print(data.decode('utf-8', 'ignore').strip())
assert b'"ok"' in data.lower()
s.close()
PY

kill "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null || true
PID=""
echo "render smoke ok"
