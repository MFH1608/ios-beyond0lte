#!/bin/bash
# system-add-gl.sh VERSION_DIR -- fresh read-only pull of SYSTEM (hash-checked), add $GL_BUILD/VERSION_DIR as
# /VERSION_DIR (no HFS compression), delta-flash only the changed 4 MiB blocks. Keeps the live copy in sync.
set -euo pipefail
V=$1
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
S10_PORT="${S10_PORT:-$HOME/Developer/s10-port}"
REPO="${B2L_ROOT:-$(cd "$HERE/../.." && pwd)}"
T="${B1L_TOOLS:-$HERE}"
A="${ADB:-adb} -s ${B2L_SERIAL:?set B2L_SERIAL (config/local.env.example)}"
L="${B2L_LIVE_DIR:-$REPO/out/live}"
O=${GL_BUILD:-$S10_PORT/build-gl}/$V
DEV="${B2L_SYSTEM_BLOCK:-/dev/block/sda25}"; BYTES="${B2L_SYSTEM_BYTES:-5976883200}"
MODEL="${B2L_MODEL:-SM-G970F}"
[ -d "$O" ]
[ "$($A get-state </dev/null)" = recovery ]
[ "$($A shell getprop ro.boot.em.model </dev/null | tr -d '\r')" = "$MODEL" ]
cd "$L"; rm -f b1l-system-live.img
( $A shell "sha256sum $DEV" </dev/null > system-device.sha256 ) &
$A exec-out "dd if=$DEV bs=4194304 2>/dev/null" </dev/null > b1l-system-live.img
wait
h=$(shasum -a 256 b1l-system-live.img | cut -c1-64); d=$(cut -c1-64 system-device.sha256)
echo "pull $h device $d"; [ "$h" = "$d" ]
rm -f "b1l-system-$V.img"; cp -c b1l-system-live.img "b1l-system-$V.img"
mnt=$(hdiutil attach -plist -nobrowse -imagekey diskimage-class=CRawDiskImage "b1l-system-$V.img" </dev/null | grep -A1 '<key>mount-point</key>' | grep -o '<string>.*</string>' | sed 's/<[^>]*>//g' | head -1)
[ -n "$mnt" ]; mdutil -i off "$mnt" >/dev/null 2>&1 || true
mkdir -p "$mnt/$V"
for f in "$O"/*; do [ -f "$f" ] && ditto --nohfsCompression "$f" "$mnt/$V/$(basename "$f")"; done   # every plain file (B1L-0044: bundle + plist)
shasum -a 256 "$mnt/$V"/*
sync; hdiutil detach "$mnt" >/dev/null
cd "$REPO"
bash "$T/flash-delta.sh" "$L/b1l-system-$V.img" system "$DEV" "$BYTES" </dev/null
cd "$L"; rm -f b1l-system-live.img; cp -c "b1l-system-$V.img" b1l-system-live.img
echo SYSTEM-OK
