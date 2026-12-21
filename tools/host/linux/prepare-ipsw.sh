#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Extract and decrypt the three iPhone17,2 23G90 DMGs needed by
# tools/host/linux/build-ios-root.sh, without macOS or the `aea` binary.
# Uses unzip for the IPSW members and `ipsw fw aea` (pure Go) for AEA1.
#
#   prepare-ipsw.sh [IPSW [OUTDIR]]
#     IPSW defaults to $IPSW or ~/Downloads/iPhone17,2_26.6.2_23G90_Restore.ipsw
#     OUTDIR defaults to $WORK/ipsw-23G90 or $repo/out/ipsw-23G90
set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
src=${1:-${IPSW:-$HOME/Downloads/iPhone17,2_26.6.2_23G90_Restore.ipsw}}
out=${2:-${WORK:-$repo/out}/ipsw-23G90}

for t in unzip ipsw python3; do
  command -v "$t" >/dev/null || { echo "missing $t" >&2; exit 1; }
done
[[ -f "$src" ]] || { echo "missing IPSW: $src (set IPSW=... or pass it as argv 1)" >&2; exit 1; }
mkdir -p "$out"
tmp=$(mktemp -d "$out/.prepare.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

check_dmg() {
  python3 -I - "$1" <<'PY'
import sys
p = sys.argv[1]
with open(p, 'rb') as f:
    head = f.read(4096)
    f.seek(0, 2)
    size = f.tell()
    f.seek(max(0, size - 512))
    tail = f.read(4)
if b'NXSB' not in head and tail != b'koly':
    sys.exit(f'{p}: neither APFS (NXSB) nor UDIF (koly) image')
PY
}

# Encrypted members: decrypt with ipsw's pure-Go AEA1 implementation.
for pair in "094-95611-090:OS" "094-96846-092:SystemOS"; do
  name=${pair%%:*}; dst=${pair##*:}
  target="$out/$dst.dmg"
  if [[ -f "$target" ]]; then
    echo "have $target"
    continue
  fi
  echo "== extract $name.dmg.aea"
  unzip -o -q "$src" "$name.dmg.aea" -d "$tmp"
  echo "== decrypt $name.dmg.aea -> $dst.dmg"
  ipsw fw aea "$tmp/$name.dmg.aea" -o "$tmp"
  mv "$tmp/$name.dmg" "$target"
done

# AppOS is an unencrypted DMG in this build.
target="$out/AppOS.dmg"
if [[ -f "$target" ]]; then
  echo "have $target"
else
  echo "== extract 094-96441-094.dmg"
  unzip -o -q "$src" "094-96441-094.dmg" -d "$tmp"
  mv "$tmp/094-96441-094.dmg" "$target"
fi

echo "== verify DMG signatures and sizes"
for f in OS SystemOS AppOS; do
  check_dmg "$out/$f.dmg"
  stat -c '%n %s bytes' "$out/$f.dmg"
done
echo "ready for: sudo env \"PATH=\$HOME/.local/bin:\$PATH\" tools/host/linux/build-ios-root.sh"
