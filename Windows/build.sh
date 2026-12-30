#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p ../.build/windows
out=../.build/windows
python3 - <<'PY'
from PIL import Image
Image.open('../Resources/AppIconMaster.png').save('../.build/windows/app.ico',sizes=[(16,16),(32,32),(48,48),(256,256)])
PY
echo '101 ICON "app.ico"' > "$out/app.rc"
(cd "$out" && zig rc /fo app.res app.rc)
zig cc -target x86_64-windows-gnu -O2 -s -Wl,--subsystem,windows dogsc.c "$out/app.res" -lmfplat -lmfreadwrite -lmfuuid -lole32 -lgdi32 -lshell32 -luser32 -lwinmm -o "$out/DogSC.exe"
