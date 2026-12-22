# Build 0110: recovery ADB regression is in the 4.14.356 kernel

The repacked recovery from build 0108 booted TWRP but the host never saw a
USB device. Two isolation images were built from the stock TWRP backup
(`recovery.img`, sha256 `f101bf73b944aa7c8789187aed5c36921ddb6520fc570b83058627621b6b8e40`)
and flashed to the recovery partition to separate kernel from ramdisk.

## Base recovery and partition

| Item | Value |
|---|---|
| Partition | `RECOVERY`, 16,512 × 4096 = 67,633,152 bytes (`sda15`) |
| Kernel | 44,363,788 bytes, `Linux 4.14.113-g55f042627`, Android clang 12.0.7, sha256 `3f80943c…` |
| Ramdisk | 10,905,981 bytes LZMA, sha256 `c68ac136…`, 3,545 entries |
| `recovery_dtbo` | 1,236,904 bytes, sha256 `a39392934f9f98997ffd50ede23f918f8bed9877ed828e57930c58a4db83904c` |
| Header | v1, pagesize 2048, `second_addr` 0x10f00000, cmdline `buildvariant=eng` |

Repacking the stock ramdisk changes nothing functional: every regular file and
symlink target is byte-identical; only symlink permission bits (0750/0644/0600
→ 0777, ignored by Linux) and directory nlink/mtime metadata differ, plus the
three added `/sbin` tools. The rebuilt ramdisk blob is sha256 `7a14f06e…`.

## Isolation images

| Image | Kernel | Ramdisk | Result |
|---|---|---|---|
| testA (`d3ef69a8…`) | ours, 4.14.356 (sha256 `2e4f39a7…`) | stock, verbatim (`c68ac136…`) | TWRP boots, **no USB on host** |
| testC (`b349a6ed…`) | MFH prebuilt 4.14.356-openela-rc1-ga412cfaf86b9, clang 21.0.0, sha256 `5d7dfe70…` | stock, verbatim (`c68ac136…`) | TWRP boots, **no USB on host** |
| build-0108 (`7118ac83…`) | ours, 4.14.356 | rebuilt with tools | TWRP boots, no USB on host |

Both test images keep the stock dtbo and header fields, with `second_addr`
restored to 0x10f00000 after `mkbootimg` (it zeroes the field when no second
stage is given). testA was flashed with `dd` from the running TWRP and its
readback matched. testC was flashed with `heimdall flash --RECOVERY` (100 %,
then reboot).

Host evidence for testA: `journalctl -k` shows only the USB disconnect at
reboot, no new enumeration. Phone-side USB is therefore never brought up by
either 4.14.356 kernel, while the 4.14.113 TWRP kernel enumerates normally
(`04e8:6860`, ADB works).

Conclusion: the ramdisk rebuild and our kernel configuration/toolchain are not
the cause. The regression is in the LineageOS 4.14.356 kernel/USB stack (or its
interaction with the stock TWRP ramdisk) compared with the 4.14.113 TWRP
kernel. MFH's prebuilt kernel from the same commit fails identically.

## `recovery/repack-image.sh`

`mkbootimg` zeroes `second_addr` when no second stage is supplied, while the
stock Exynos header keeps `0x10f00000`. The script now copies the static header
fields from the base image (magic, load addresses, `second_size`,
`second_addr`, `tags_addr`, pagesize, header version, os_version), rejects
any difference in name/board, cmdline or extra_cmdline, and verifies
`second_addr` on the repacked image. A fresh repack with the current tools has
sha256 `47c5dae554891c22b0edbc2fef1466efe6f0d14879157ddb0c9a1a929f9b14c4`
(repeated runs differ only in ramdisk mtimes).

## Heimdall note

`heimdall print-pit --no-reboot` finishes the Odin session on the phone; the
download agent then stops answering handshakes (and the EndSession reboot
packet) until a full power cycle, even across USB re-plug. Flash directly with
`heimdall flash --RECOVERY …` as the first session; the PIT was already
verified above. With the Power key dead, the power cycle required unplugging
the battery.

## Device state

The stock TWRP recovery (`f101bf73…`) was flashed back and ADB works again
(`RR8M20M904Z`, `adb devices -l` shows `product:omni_beyond0lte`). BOOT still
holds boot-12. The HFS+ kernel/tools recovery remains pending until the USB
regression is fixed (options: diagnose the 4.14.356 USB path, or backport
HFS+ into the 4.14.113 kernel).
