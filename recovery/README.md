# iOS-aware OrangeFox recovery for beyond0lte

Optional recovery additions for the S10e `beyond0lte` OrangeFox device tree
(`MFH1608/android_device_samsung_beyond0lte-ios`). They let the recovery mount,
check and flash the B2L HFS+/HFSX volumes instead of relying only on the host
`adb` flash scripts.

Recovery does **not** run iOS. It is a Linux recovery: it can inspect, fsck,
mount and write the partitions that the XNU/UEFI loader boots from.

## Contents

| Path | Purpose |
| --- | --- |
| `kernel/hfsplus.fragment` | `CONFIG_HFSPLUS_FS=y` (+ NLS UTF-8) merged into `exynos9820-beyond0lte_defconfig` |
| `kernel/build-image.sh` | Reproducible LineageOS kernel build at pinned commit `a412cfaf86b9`, verifies HFS+ is built-in |
| `root/sbin/b2l-ios` | `status`, `fsck`, `mount`, `umount`, guarded `flash` |
| `dm/b2l-dm.c` | Static device-mapper helper mapping the exact HFS+/HFSX volume size for fsck/mount |
| `install-to-devicetree.sh` | Copies `recovery/root` (+ optional kernel) into a device tree checkout |
| `repack-image.sh` | Repacks an existing TWRP/OrangeFox `recovery.img` with the new kernel and tools (no AOSP build) |
| `devicetree/` | Notes for the two OrangeFox forks (`BoardConfig` needs the device-dir and chmod hook) |

The static `mkfs.hfsplus`/`fsck.hfsplus`/`b2l-dm` binaries are built by
`tools/host/linux/build-recovery-tools.sh` and are intentionally not committed.

## Quick start

```sh
# 1. static aarch64 HFS+ tools (Zig's musl; the wheel is cached in ~/.cache/b2l-recovery)
tools/host/linux/build-recovery-tools.sh

# 2. HFS+-enabled recovery kernel (uses system clang unless AOSP_CLANG is set).
#    A 4.14 kernel needs GNU make 4.3; see docs/recovery.md when make is 4.4+.
MAKE_BIN="$HOME/.local/make-4.3/bin/make" recovery/kernel/build-image.sh

# 3a. fast path: repack an existing TWRP/OrangeFox recovery image
recovery/repack-image.sh /path/to/base-recovery.img
# -> out/recovery/recovery.img (67,633,152 bytes)

# 3b. or install into the device tree checkout and build OrangeFox
recovery/install-to-devicetree.sh ~/fox_12.1/device/samsung/beyond0lte \
  --kernel out/recovery/Image --dependencies
cd ~/fox_12.1
export FOX_BUILD_DEVICE=beyond0lte
source build/envsetup.sh
lunch twrp_beyond0lte-eng
mka adbd recoveryimage
```

On the phone:

```sh
b2l-ios status
b2l-ios fsck system
b2l-ios mount system            # read-only under /mnt/b2l-ios/system
b2l-ios umount system
b2l-ios flash system /external_sd/system.img
```

## Guards

`b2l-ios` only resolves `boot`/`system`/`userdata` through
`/dev/block/by-name`, checks the resolved block (`sda14`/`sda25`/`sda31`) and
its exact size, refuses mounted targets, and refuses an image whose magic does
not match the target (Android `ANDROID!` for boot, HFS+/HFSX at offset 1024 for
system/userdata). Large images are written in verified 256 MiB chunks and can
be resumed. No command can repartition the phone or touch GPT/EFS.

`fsck ... repair` needs `B2L_CONFIRM_REPAIR=yes`; `mount ... rw` needs
`B2L_CONFIRM_RW=yes` and a passing read-only fsck.

`fsck`/`mount` run on a device-mapper linear device covering exactly the
HFS+/HFSX volume (`blockSize * totalBlocks`), because SYSTEM has a 16 MiB log
tail after its volume and USERDATA is larger than its 32 GiB root. The mapping
is removed on `umount`; the raw partitions and GPT are untouched.

## Why no `recovery.fstab` entry

SYSTEM/USERDATA can still hold Android ext4/f2fs images. Adding HFS+ to the
main fstab would let TWRP auto-mount or format the wrong filesystem. Use
`b2l-ios` explicitly instead.