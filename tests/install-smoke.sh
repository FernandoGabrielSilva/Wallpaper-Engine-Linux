#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
DEST="$TMP/dest"
PREFIX="$TMP/prefix"
mkdir -p "$DEST" "$PREFIX"
# Requires built binary
if [[ ! -x "$ROOT/build/linux-wallpaper-engine" ]]; then
  echo "build/linux-wallpaper-engine missing; build first" >&2
  exit 1
fi
bash "$ROOT/install/install.sh" --prefix "$PREFIX" --destdir "$DEST" --binary "$ROOT/build/linux-wallpaper-engine"
test -x "$DEST$PREFIX/bin/linux-wallpaper-engine"
test -f "$DEST$PREFIX/share/applications/linux-wallpaper-engine.desktop"
test -f "$DEST$PREFIX/lib/systemd/user/linux-wallpaper-engine.service"
echo "install smoke ok"
