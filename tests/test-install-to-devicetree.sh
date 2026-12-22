#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
dt="$tmp/device"
mkdir -p "$dt/prebuilt"
printf 'PRODUCT_MAKEFILES := $(LOCAL_DIR)/twrp_beyond0lte.mk\nCOMMON_LUNCH_CHOICES := twrp_beyond0lte-eng\n' \
  > "$dt/AndroidProducts.mk"
: > "$dt/twrp_beyond0lte.mk"
printf 'DEVICE_PATH := device/samsung/beyond0lte\n' > "$dt/BoardConfig.mk"
printf 'old-kernel\n' > "$dt/prebuilt/Image"
printf 'new-kernel\n' > "$tmp/Image"

"$root/recovery/install-to-devicetree.sh" "$dt" --kernel "$tmp/Image" --dependencies >/dev/null
"$root/recovery/install-to-devicetree.sh" "$dt" --kernel "$tmp/Image" --dependencies >/dev/null

grep -c '^TARGET_RECOVERY_DEVICE_DIRS += \$(DEVICE_PATH)$' "$dt/BoardConfig.mk" | grep -qx 1
grep -c 'for f in b2l-ios mkfs.hfsplus fsck.hfsplus b2l-dm' "$dt/BoardConfig.mk" | grep -qx 1
grep -q 'BOARD_RECOVERY_IMAGE_PREPARE +=' "$dt/BoardConfig.mk"
[[ -x "$dt/recovery/root/sbin/b2l-ios" ]]
cmp -s "$root/recovery/root/sbin/b2l-ios" "$dt/recovery/root/sbin/b2l-ios"
cmp -s "$tmp/Image" "$dt/prebuilt/Image"
grep -q 'MFH1608/android_device_samsung_exynos9820-common-ios' "$dt/twrp.dependencies"

# Execute the generated BOARD_RECOVERY_IMAGE_PREPARE hook like AOSP does.
mkdir -p "$tmp/root/sbin"
for f in b2l-ios mkfs.hfsplus fsck.hfsplus b2l-dm; do
  : > "$tmp/root/sbin/$f"
  chmod 0644 "$tmp/root/sbin/$f"
done
printf 'TARGET_RECOVERY_ROOT_OUT := %s\ninclude %s\nall:\n\t$(BOARD_RECOVERY_IMAGE_PREPARE)\n' \
  "$tmp/root" "$dt/BoardConfig.mk" > "$tmp/Makefile"
make -s -C "$tmp" all
for f in b2l-ios mkfs.hfsplus fsck.hfsplus b2l-dm; do
  [[ $(stat -c %a "$tmp/root/sbin/$f") == 755 ]]
done
echo 'install-to-devicetree OK'
