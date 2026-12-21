#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Check the Linux host prerequisites for tools/host/linux/build-ios-root.sh and
# build-system-image.sh. Does not need root and touches no phone.
set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
work=${1:-$repo/out}
fail=0
missing=0

ok()   { printf '  ok   %s\n' "$*"; }
warn() { printf '  warn %s\n' "$*"; }
bad()  { printf '  FAIL %s\n' "$*"; fail=1; }

echo "== host tools"
for t in apfs-fuse mkfs.hfsplus fsck.hfsplus ipsw cc python3 unzip fusermount3 modinfo; do
  if command -v "$t" >/dev/null 2>&1; then
    ok "$t -> $(command -v "$t")"
  else
    bad "missing $t"
    missing=1
  fi
done

echo "== HFS+ kernel support"
if grep -qw hfsplus /proc/filesystems; then
  ok "hfsplus is already loaded"
elif modinfo hfsplus >/dev/null 2>&1; then
  ok "hfsplus module present; scripts run 'sudo modprobe hfsplus'"
else
  bad "no hfsplus kernel module (WSL: set HFSPLUS_KO=/path/hfsplus.ko)"
fi

echo "== FUSE and disk space"
[[ -e /dev/fuse ]] && ok "/dev/fuse present" || bad "/dev/fuse missing"
mkdir -p "$work"
avail_kb=$(df -Pk "$work" | awk 'NR==2 {print $4}')
avail_gib=$((avail_kb / 1024 / 1024))
if (( avail_gib >= 80 )); then
  ok "${avail_gib} GiB free under $work (>= 80 GiB recommended)"
else
  warn "${avail_gib} GiB free under $work (< 80 GiB recommended for IPSW + images)"
fi

echo "== tool self-tests"
if (( missing == 0 )); then
  tmp=$(mktemp -d "${TMPDIR:-/tmp}/b2l-host-check.XXXXXX")
  trap 'rm -rf "$tmp"' EXIT

  # Case-sensitive Journaled HFS+ must pass fsck after journal init, as the
  # firmware's root loader requires.
  truncate -s 256M "$tmp/root.hfs"
  if mkfs.hfsplus -s -J -v B2LCHECK "$tmp/root.hfs" >/dev/null 2>&1 &&
     python3 -I "$repo/tools/host/linux/hfs-journal-init.py" "$tmp/root.hfs" >/dev/null 2>&1 &&
     fsck.hfsplus -f -n "$tmp/root.hfs" >/dev/null 2>&1; then
    ok "mkfs.hfsplus -s -J + journal init + fsck.hfsplus"
  else
    bad "HFS+ case-sensitive image self-test failed"
  fi

  # The Linux build uses ipsw's pure-Go AEA implementation when /usr/bin/aea
  # is absent. Exercise an encrypt/decrypt round trip.
  printf 'b2l host aea self-test\n' > "$tmp/plain"
  mkdir -p "$tmp/aea" "$tmp/dec"
  key=$(python3 -c 'import base64; print(base64.b64encode(b"B" * 32).decode())')
  if ipsw fw aea "$tmp/plain" -e --key-val "$key" -o "$tmp/aea" >/dev/null 2>&1 &&
     ipsw fw aea "$tmp/aea/plain.aea" --key-val "$key" -o "$tmp/dec" >/dev/null 2>&1 &&
     cmp -s "$tmp/plain" "$tmp/dec/plain"; then
    ok "ipsw AEA round trip (pure Go)"
  else
    bad "ipsw AEA round trip failed"
  fi
fi

echo "== note"
echo "  build scripts need root plus the same PATH, e.g.:"
echo "  sudo env \"PATH=\$HOME/.local/bin:\$PATH\" tools/host/linux/build-ios-root.sh"
(( fail == 0 )) && echo "host check passed" || { echo "host check failed" >&2; exit 1; }
