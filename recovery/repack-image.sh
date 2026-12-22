#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Repack an existing TWRP/OrangeFox recovery image for beyond0lte with the
# HFS+-enabled kernel and the B2L iOS tools, without rebuilding AOSP.
#
#   recovery/repack-image.sh BASE_RECOVERY_IMG [--kernel IMAGE] [--out OUTPUT]
#
# Defaults:
#   --kernel  out/recovery/Image
#   --out     out/recovery/recovery.img
#   tools     out/recovery/root/sbin/{b2l-dm,mkfs.hfsplus,fsck.hfsplus}
#
# The base image's header (offsets, cmdline, os_version, dtbo) and ramdisk are
# preserved; only the kernel is replaced and b2l-ios/b2l-dm/mkfs.hfsplus/fsck.hfsplus
# are added under /sbin. The result is padded to the recovery partition size
# (67,633,152 bytes).
set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
part_size=67633152

usage() {
  echo "usage: $0 BASE_RECOVERY_IMG [--kernel IMAGE] [--out OUTPUT]" >&2
  exit 2
}
[[ $# -ge 1 ]] || usage
base=$1; shift
[[ -f "$base" ]] || { echo "missing base recovery image: $base" >&2; exit 1; }
kernel=$repo/out/recovery/Image
out=$repo/out/recovery/recovery.img
while [[ $# -gt 0 ]]; do
  case "$1" in
    --kernel) [[ $# -ge 2 ]] || usage; kernel=$2; shift 2 ;;
    --out) [[ $# -ge 2 ]] || usage; out=$2; shift 2 ;;
    *) usage ;;
  esac
done

b2l_ios=$repo/recovery/root/sbin/b2l-ios
tools=${RECOVERY_TOOLS_DIR:-$repo/out/recovery/root/sbin}
for f in "$kernel" "$b2l_ios" "$tools/b2l-dm" "$tools/mkfs.hfsplus" "$tools/fsck.hfsplus"; do
  [[ -f "$f" ]] || { echo "missing $f" >&2; exit 1; }
done
for t in unpack_bootimg mkbootimg cpio lzma find sort sha256sum truncate; do
  command -v "$t" >/dev/null || { echo "missing host tool: $t" >&2; exit 1; }
done

work=$(mktemp -d "${TMPDIR:-/tmp}/b2l-repack.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/unpack" "$work/root" "$work/verify"

echo "== unpack $base"
# Let unpack_bootimg give us the exact mkbootimg arguments for this header.
eval "mk_args=( $(unpack_bootimg --boot_img "$base" --out "$work/unpack" --format=mkbootimg) )"

# Detect the ramdisk compression from its magic.
rd=$work/unpack/ramdisk
rd_magic=$(od -An -tx1 -N6 "$rd" | tr -d ' \n')
case "$rd_magic" in
  5d0000*) comp=lzma ;;
  1f8b*)   comp=gzip ;;
  *) echo "unsupported ramdisk compression (magic $rd_magic)" >&2; exit 1 ;;
esac
echo "== decompress ramdisk ($comp)"
case "$comp" in
  lzma) lzma -dc "$rd" > "$work/ramdisk.cpio" ;;
  gzip) gzip -dc "$rd" > "$work/ramdisk.cpio" ;;
esac
(cd "$work/root" && cpio -idm --no-absolute-filenames --quiet < "$work/ramdisk.cpio")

[[ -e "$work/root/sbin/sh" || -L "$work/root/sbin/sh" ]] || { echo "base ramdisk has no /sbin/sh" >&2; exit 1; }
echo "== install B2L tools into /sbin"
install -m755 "$b2l_ios" "$work/root/sbin/b2l-ios"
install -m755 "$tools/b2l-dm" "$work/root/sbin/b2l-dm"
install -m755 "$tools/mkfs.hfsplus" "$work/root/sbin/mkfs.hfsplus"
install -m755 "$tools/fsck.hfsplus" "$work/root/sbin/fsck.hfsplus"

echo "== rebuild ramdisk"
(cd "$work/root" && find . -mindepth 1 -print0 | LC_ALL=C sort -z | \
  cpio --null -o -H newc --owner 0:0 --quiet > "$work/ramdisk.cpio")
case "$comp" in
  lzma) lzma -9 -c "$work/ramdisk.cpio" > "$work/unpack/ramdisk" ;;
  gzip) gzip -9 -n -c "$work/ramdisk.cpio" > "$work/unpack/ramdisk" ;;
esac

echo "== replace kernel"
install -m644 "$kernel" "$work/unpack/kernel"

echo "== mkbootimg"
mkdir -p "$(dirname "$out")"
mkbootimg "${mk_args[@]}" -o "$work/new-recovery.img"

# mkbootimg zeroes second_addr when no second stage is supplied, while the
# stock Exynos image keeps second_offset in the header. Preserve every static
# header field of the base image and verify they still match after patching.
python3 - "$base" "$work/new-recovery.img" <<'PY'
import struct, sys
base_path, new_path = sys.argv[1], sys.argv[2]
fmt = "<8s10I"
b = open(base_path, "rb").read(2048)
image = bytearray(open(new_path, "rb").read())
bf = list(struct.unpack_from(fmt, b, 0))
nf = list(struct.unpack_from(fmt, image, 0))
# magic, kernel_addr, ramdisk_addr, second_size, second_addr, tags_addr,
# page_size, header_version, os_version
for i in (0, 2, 4, 5, 6, 7, 8, 9, 10):
    nf[i] = bf[i]
struct.pack_into(fmt, image, 0, *nf)
# name/board, cmdline and extra_cmdline must be byte-identical
for lo, hi, label in ((48, 64, "name/board"), (64, 576, "cmdline"),
                      (608, 1632, "extra_cmdline")):
    if b[lo:hi] != bytes(image[lo:hi]):
        sys.exit(f"header {label} differs from base image")
open(new_path, "wb").write(image)
print(f"second_addr preserved: 0x{bf[6]:08x}")
PY

new_size=$(stat -c %s "$work/new-recovery.img")
if (( new_size > part_size )); then
  echo "repacked image ($new_size) exceeds recovery partition ($part_size)" >&2
  exit 1
fi
cp -f "$work/new-recovery.img" "$out"
truncate -s "$part_size" "$out"

echo "== verify"
unpack_bootimg --boot_img "$out" --out "$work/verify" --format=info > "$work/verify/info" 2>&1
verify_kernel=$(sha256sum "$work/verify/kernel" | cut -d' ' -f1)
want_kernel=$(sha256sum "$kernel" | cut -d' ' -f1)
[[ "$verify_kernel" = "$want_kernel" ]] || {
  echo "kernel mismatch after repack: $verify_kernel != $want_kernel" >&2
  exit 1
}
base_dtbo=$(sha256sum "$work/unpack/recovery_dtbo" 2>/dev/null | cut -d' ' -f1 || true)
new_dtbo=$(sha256sum "$work/verify/recovery_dtbo" 2>/dev/null | cut -d' ' -f1 || true)
[[ "$base_dtbo" = "$new_dtbo" ]] || {
  echo "recovery_dtbo changed after repack" >&2
  exit 1
}
base_saddr=$(od -An -tx4 -j 28 -N 4 "$base" | tr -d ' \n')
new_saddr=$(od -An -tx4 -j 28 -N 4 "$out" | tr -d ' \n')
[[ "$base_saddr" = "$new_saddr" ]] || {
  echo "second_addr changed after repack: $new_saddr != $base_saddr" >&2
  exit 1
}
case "$comp" in
  lzma) lzma -dc "$work/verify/ramdisk" > "$work/verify/ramdisk.cpio" ;;
  gzip) gzip -dc "$work/verify/ramdisk" > "$work/verify/ramdisk.cpio" ;;
esac
mkdir -p "$work/verify/root"
(cd "$work/verify/root" && cpio -idm --no-absolute-filenames --quiet < "$work/verify/ramdisk.cpio")
for f in b2l-ios b2l-dm mkfs.hfsplus fsck.hfsplus; do
  case "$f" in
    b2l-ios) src=$b2l_ios ;;
    *) src=$tools/$f ;;
  esac
  [[ -x "$work/verify/root/sbin/$f" ]] || { echo "missing /sbin/$f in repacked ramdisk" >&2; exit 1; }
  [[ "$(sha256sum "$src" | cut -d' ' -f1)" = "$(sha256sum "$work/verify/root/sbin/$f" | cut -d' ' -f1)" ]] || {
    echo "/sbin/$f content mismatch" >&2
    exit 1
  }
done

echo "built $out ($(stat -c %s "$out") bytes)"
echo "sha256 $(sha256sum "$out" | cut -d' ' -f1)"
echo "kernel $want_kernel"
echo "partition size $part_size; image payload $new_size; padding $((part_size - new_size))"