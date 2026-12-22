#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Verify a built OrangeFox/TWRP recovery.img for beyond0lte without flashing it.
#
#   tools/host/verify-recovery-image.sh recovery.img [--expect-sha256 HEX]
#
# Checks the Android boot header/partition bound, unpacks the kernel and
# ramdisk, requires b2l-ios, b2l-dm and the static aarch64 HFS+ tools in /sbin, checks
# that the kernel contains the HFS+ driver, and rejects HFS+/APFS entries in
# the main recovery.fstab.
set -euo pipefail
part_size=67633152
usage() {
  echo "usage: $0 RECOVERY_IMG [--expect-sha256 HEX]" >&2
  exit 2
}
[[ $# -ge 1 ]] || usage
img=$1; shift
expect=
while [[ $# -gt 0 ]]; do
  case "$1" in
    --expect-sha256) [[ $# -ge 2 ]] || usage; expect=${2#sha256:}; shift 2 ;;
    *) usage ;;
  esac
done
[[ -f "$img" ]] || { echo "missing image: $img" >&2; exit 1; }
for t in unpack_bootimg cpio python3 strings sha256sum file; do
  command -v "$t" >/dev/null || { echo "missing host tool: $t" >&2; exit 1; }
done

size=$(stat -c %s "$img")
sha=$(sha256sum "$img" | cut -d' ' -f1)
echo "image:  $img"
echo "size:   $size bytes (partition $part_size)"
echo "sha256: $sha"
if [[ -n "$expect" && "$sha" != "$expect" ]]; then
  echo "ERROR: sha256 mismatch (expected $expect)" >&2
  exit 1
fi
if (( size > part_size )); then
  echo "ERROR: image does not fit the recovery partition" >&2
  exit 1
fi
head -c 8 "$img" | grep -q '^ANDROID!$' || { echo "ERROR: not an Android boot image" >&2; exit 1; }

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
unpack_bootimg --boot_img "$img" --out "$tmp/unpack" --format=info > "$tmp/bootinfo.txt"
cat "$tmp/bootinfo.txt"
[[ -s "$tmp/unpack/kernel" ]] || { echo "ERROR: empty kernel" >&2; exit 1; }
[[ -s "$tmp/unpack/ramdisk" ]] || { echo "ERROR: empty ramdisk" >&2; exit 1; }

if ! grep -aq 'hfsplus: ' "$tmp/unpack/kernel"; then
  echo "ERROR: kernel does not contain the HFS+ driver strings" >&2
  exit 1
fi
echo "kernel: HFS+ driver strings present"

python3 - "$tmp/unpack/ramdisk" "$tmp/ramdisk.cpio" <<'PY'
import bz2, gzip, lzma, sys
src, dst = sys.argv[1], sys.argv[2]
data = open(src, 'rb').read()
magic = data[:8]
if magic.startswith(b'\x5d\x00\x00'):
    out = lzma.decompress(data, format=lzma.FORMAT_ALONE)
elif magic.startswith(b'\xfd7zXZ\x00'):
    out = lzma.decompress(data)
elif magic.startswith(b'\x1f\x8b'):
    out = gzip.decompress(data)
elif magic.startswith(b'BZh'):
    out = bz2.decompress(data)
elif magic.startswith(b'070701') or magic.startswith(b'070702'):
    out = data
else:
    raise SystemExit('unsupported ramdisk compression magic: ' + magic.hex())
open(dst, 'wb').write(out)
PY

mkdir -p "$tmp/root"
(cd "$tmp/root" && cpio -idm --no-absolute-filenames --quiet < "$tmp/ramdisk.cpio")
for f in b2l-ios b2l-dm mkfs.hfsplus fsck.hfsplus; do
  p="$tmp/root/sbin/$f"
  [[ -f "$p" ]] || { echo "ERROR: missing /sbin/$f in ramdisk" >&2; exit 1; }
  [[ -x "$p" ]] || { echo "ERROR: /sbin/$f is not executable" >&2; exit 1; }
  echo "ramdisk: /sbin/$f $(stat -c %s "$p") bytes"
done
for f in b2l-dm mkfs.hfsplus fsck.hfsplus; do
  file "$tmp/root/sbin/$f" | grep -q 'ARM aarch64.*statically linked' || {
    echo "ERROR: /sbin/$f is not a static aarch64 binary" >&2
    exit 1
  }
done
head -1 "$tmp/root/sbin/b2l-ios" | grep -q '^#!/sbin/sh$' || {
  echo "ERROR: /sbin/b2l-ios has an unexpected interpreter" >&2
  exit 1
}

fstab="$tmp/root/system/etc/recovery.fstab"
if [[ -f "$fstab" ]] && grep -v '^[[:space:]]*#' "$fstab" | grep -qiE '(^|[[:space:]])(hfs|hfsplus|hfsx|apfs)([[:space:]]|$)'; then
  echo "ERROR: main recovery.fstab contains an HFS+/APFS entry" >&2
  exit 1
fi
echo "fstab: no HFS+/APFS entry"
echo "VERIFY_OK"
