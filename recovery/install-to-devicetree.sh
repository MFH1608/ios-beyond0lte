#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Install the B2L iOS recovery additions into a beyond0lte OrangeFox device tree
# (e.g. a checkout of MFH1608/android_device_samsung_beyond0lte-ios).
#
#   recovery/install-to-devicetree.sh DEVICE_TREE
#   recovery/install-to-devicetree.sh DEVICE_TREE --kernel out/recovery/Image
#   recovery/install-to-devicetree.sh DEVICE_TREE --dependencies
#
# Copies recovery/root (b2l-ios + static HFS+ tools and b2l-dm if built), optionally
# replaces prebuilt/Image with the HFS+-enabled kernel, and optionally points
# twrp.dependencies at the MFH1608 common fork. Nothing else is modified.
set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

usage() {
  echo "usage: $0 DEVICE_TREE [--kernel IMAGE] [--dependencies]" >&2
  exit 2
}
[[ $# -ge 1 ]] || usage
dest=$(cd "$1" 2>/dev/null && pwd) || { echo "no such directory: $1" >&2; exit 1; }
shift
kernel=
dependencies=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --kernel) [[ $# -ge 2 ]] || usage; kernel=$2; shift 2 ;;
    --dependencies) dependencies=1; shift ;;
    *) usage ;;
  esac
done

[[ -f "$dest/AndroidProducts.mk" && -f "$dest/twrp_beyond0lte.mk" ]] || {
  echo "$dest does not look like the beyond0lte device tree" >&2
  exit 1
}
grep -q 'beyond0lte' "$dest/AndroidProducts.mk" || {
  echo "$dest/AndroidProducts.mk does not mention beyond0lte" >&2
  exit 1
}

# recovery/root is only merged into the ramdisk for directories listed in
# TARGET_RECOVERY_DEVICE_DIRS. The common BoardConfig adds only COMMON_PATH,
# so the device path must be listed here too.
if ! grep -Eq '^[[:space:]]*TARGET_RECOVERY_DEVICE_DIRS[[:space:]]*\\?\+?=.*(DEVICE_PATH|\$\(DEVICE_PATH\))' "$dest/BoardConfig.mk"; then
  printf '\n# Include this device recovery/root (b2l-ios and the static HFS+ tools).\nTARGET_RECOVERY_DEVICE_DIRS += $(DEVICE_PATH)\n' >> "$dest/BoardConfig.mk"
  echo "added TARGET_RECOVERY_DEVICE_DIRS += \$(DEVICE_PATH) to $dest/BoardConfig.mk"
fi

# AOSP's recovery/root copy does not preserve executable bits. Restore them in
# the BOARD_RECOVERY_IMAGE_PREPARE hook, which runs after the copy and before
# mkbootfs creates the ramdisk.
if grep -q 'for f in b2l-ios mkfs.hfsplus fsck.hfsplus;' "$dest/BoardConfig.mk"; then
  sed -i 's/for f in b2l-ios mkfs.hfsplus fsck.hfsplus;/for f in b2l-ios mkfs.hfsplus fsck.hfsplus b2l-dm;/' "$dest/BoardConfig.mk"
  echo "updated BOARD_RECOVERY_IMAGE_PREPARE chmod list in $dest/BoardConfig.mk"
elif ! grep -q 'for f in b2l-ios mkfs.hfsplus fsck.hfsplus b2l-dm;' "$dest/BoardConfig.mk"; then
  cat >> "$dest/BoardConfig.mk" <<'EOF'

# The recovery root copy drops executable bits; restore them before mkbootfs.
BOARD_RECOVERY_IMAGE_PREPARE += \
    for f in b2l-ios mkfs.hfsplus fsck.hfsplus b2l-dm; do \
        if [ -f $(TARGET_RECOVERY_ROOT_OUT)/sbin/$$f ]; then \
            chmod 0755 $(TARGET_RECOVERY_ROOT_OUT)/sbin/$$f; \
        fi; \
    done;
EOF
  echo "added BOARD_RECOVERY_IMAGE_PREPARE chmod for recovery tools to $dest/BoardConfig.mk"
fi

mkdir -p "$dest/recovery/root/sbin"
install -m755 "$repo/recovery/root/sbin/b2l-ios" "$dest/recovery/root/sbin/b2l-ios"
for b in mkfs.hfsplus fsck.hfsplus b2l-dm; do
  for src in "$repo/recovery/root/sbin/$b" "$repo/out/recovery/root/sbin/$b"; do
    if [[ -f "$src" ]]; then
      install -m755 "$src" "$dest/recovery/root/sbin/$b"
      echo "installed $b"
      break
    fi
  done
  [[ -f "$dest/recovery/root/sbin/$b" ]] || {
    echo "warning: $b not built yet; run tools/host/linux/build-recovery-tools.sh" >&2
  }
done
echo "installed b2l-ios into $dest/recovery/root/sbin"

if [[ -n "$kernel" ]]; then
  [[ -f "$kernel" ]] || { echo "missing kernel image: $kernel" >&2; exit 1; }
  install -m644 "$kernel" "$dest/prebuilt/Image"
  echo "replaced $dest/prebuilt/Image ($(stat -c %s "$dest/prebuilt/Image") bytes, sha256 $(sha256sum "$dest/prebuilt/Image" | cut -d' ' -f1))"
fi

if [[ "$dependencies" == 1 ]]; then
  cat > "$dest/twrp.dependencies" <<'EOF'
[
  {
    "repository": "MFH1608/android_device_samsung_exynos9820-common-ios",
    "target_path": "device/samsung/exynos9820-common",
    "branch": "fox_12.1"
  }
]
EOF
  echo "updated $dest/twrp.dependencies -> MFH1608 common fork"
fi

cat <<EOF

next in the OrangeFox fox_12.1 tree:
  1. put this checkout at device/samsung/beyond0lte
  2. clone MFH1608/android_device_samsung_exynos9820-common-ios -b fox_12.1 \\
       to device/samsung/exynos9820-common
  3. make sure recovery/root/sbin/{b2l-ios,b2l-dm,fsck.hfsplus,mkfs.hfsplus} are present
  4. export FOX_BUILD_DEVICE=beyond0lte; source build/envsetup.sh; lunch twrp_beyond0lte-eng
  5. mka adbd recoveryimage
EOF
