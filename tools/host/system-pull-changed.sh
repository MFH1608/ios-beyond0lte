#!/bin/bash
# system-pull-changed.sh -- bring out/live/b1l-system-live.img up to what the phone's SYSTEM holds now, reading only the
# 4 MiB blocks the phone changed since the last write (as system-add-fast.sh does before a flash). Nothing is written to
# the phone. Used to read back files the phone wrote on SYSTEM (B1L-0086: /b2l-dump, the Metal driver's shader dumps).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
S10_PORT="${S10_PORT:-$HOME/Developer/s10-port}"
REPO="${B2L_ROOT:-$(cd "$HERE/../.." && pwd)}"
T="${B1L_TOOLS:-$HERE}"
A="${ADB:-adb} -s ${B2L_SERIAL:?set B2L_SERIAL (config/local.env.example)}"
L="${B2L_LIVE_DIR:-$REPO/out/live}"
DEV="${B2L_SYSTEM_BLOCK:-/dev/block/sda25}"; BYTES="${B2L_SYSTEM_BYTES:-5976883200}"
[ "$($A get-state </dev/null)" = recovery ]
cd "$L"
[ -f b1l-system-live.img ] && [ -f b1l-system-live.blockhashes ] || { echo "no live copy to bring up to date" >&2; exit 1; }
bash "$T/hash-device.sh" $DEV $BYTES > phone.blockhashes
[ "$(wc -l < phone.blockhashes)" -eq "$(wc -l < b1l-system-live.blockhashes)" ]
paste -d' ' phone.blockhashes b1l-system-live.blockhashes | awk '$1!=$2{print NR-1, $1}' > changed.blocks
n=$(wc -l < changed.blocks | tr -d ' ')
echo "$n blocks changed on the phone"
[ "$n" -le 256 ] || { echo "too many changed blocks for a partial read" >&2; exit 1; }
while read -r b h <&3; do
	$A exec-out "dd if=$DEV bs=4194304 skip=$b count=1 2>/dev/null" </dev/null > block.tmp
	[ "$(shasum -a 256 block.tmp | cut -c1-64)" = "$h" ] || { echo "block $b: pulled bytes differ from the phone's hash" >&2; exit 1; }
	dd if=block.tmp of=b1l-system-live.img bs=4194304 seek=$b conv=notrunc 2>/dev/null
done 3< changed.blocks
rm -f block.tmp
cp phone.blockhashes b1l-system-live.blockhashes
echo "live copy brought up to the phone ($n blocks)"
