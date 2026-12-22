# Build 0107: repacked TWRP recovery with HFS+ kernel and b2l-ios

The recovery partition backup taken on 2026-12-21 was repacked with the
HFS+-enabled kernel from build 0106 and the guarded `b2l-ios` tools. Nothing
was flashed; the phone is still unchanged.

## Base image

`recovery.img` from `/home/fikry/Downloads/b2l-backup-20261221_143922/`
(sha256 `f101bf73b944aa7c8789187aed5c36921ddb6520fc570b83058627621b6b8e40`):

| Field | Value |
|---|---|
| Type | Android boot image header v1 (`ANDROID!`), pagesize 2048 |
| Recovery | TWRP 3.7.0_9-2, Android 12.0.0, patch 2023-01 |
| Cmdline | `buildvariant=eng` |
| Kernel | 44,363,788 bytes, Linux 4.14.356-openela-rc1 |
| Ramdisk | 10,905,981 bytes, LZMA, 3,545 entries, all uid/gid 0 |
| `recovery_dtbo` | 1,236,904 bytes, sha256 `a39392934f9f98997ffd50ede23f918f8bed9877ed828e57930c58a4db83904c` |
| Partition size | 67,633,152 bytes |

The ramdisk has `/sbin` as the recovery binary directory (`/sbin/sh` exists,
PATH starts with `/sbin`) and `/system -> /system_root/system`; `/system/bin`
does not exist. Therefore the tools were moved from
`recovery/root/system/bin` to `recovery/root/sbin`, and `b2l-ios` now uses
`#!/sbin/sh`, `/sbin/fsck.hfsplus` and `/sbin/mkfs.hfsplus`.

## Repack

Added `recovery/repack-image.sh`: unpacks a base image with `unpack_bootimg`,
keeps its header arguments and `recovery_dtbo`, replaces the kernel, adds the
three files to `/sbin`, repacks the ramdisk as LZMA and builds with
`mkbootimg`. It verifies the result by unpacking it again and refuses an image
larger than the partition; the remainder is zero-padded.

```sh
recovery/repack-image.sh \
  /home/fikry/Downloads/b2l-backup-20261221_143922/recovery.img
```

| Item | Value |
|---|---|
| `out/recovery/recovery.img` | 67,633,152 bytes |
| SHA-256 | `8957680b50e538c002a79e4dd8a0329700d87bed4a25aa403b517a46ca5ac4c6` |
| Kernel | 47,114,264 bytes, sha256 `2e4f39a7ef587e70f0290277f72f501b3afa25c864addd1ef23b4592a70caec7` |
| Ramdisk | 10,243,680 bytes LZMA (smaller than the base despite the added tools) |
| Payload before padding | 58,599,424 bytes (9,033,728 bytes zero padding) |
| Header | same addresses, pagesize, cmdline, `os_version` 12.0.0 / 2023-01, header v1 |
| `recovery_dtbo` | unchanged (`a3939293…3904c`) |

Verification after unpacking the new image:

- kernel sha256 equals `out/recovery/Image`;
- `recovery_dtbo` sha256 equals the base;
- the extracted ramdisk has the original 3,545 entries with identical modes
  and symlink targets, plus only:
  - `/sbin/b2l-ios` (12,570 bytes, mode 755)
  - `/sbin/mkfs.hfsplus` (77,384 bytes, mode 755,
    `3153c7293cee2be68a2d740c60a8e93327eefd479f4e313939d380c3e765ab6c`)
  - `/sbin/fsck.hfsplus` (288,360 bytes, mode 755,
    `afdc524e4125a48006ffe9cae54f4f90dce2b03c8b81ac3911107e667a95641d`)

The only header field that differs besides sizes/offsets/ID is `second_addr`:
the base stores `0x10f00000` with `second_size = 0`; `mkbootimg` writes `0`
when no second image is passed. `second_size` is 0, so it is unused.

`tools/host/linux/build-recovery-tools.sh` was re-run at its new default output
directory `out/recovery/root/sbin`; both binaries reproduced the same hashes.

## Next

1. With the phone in Download mode and explicit approval, flash
   `out/recovery/recovery.img` to the recovery partition only (verify the
   partition name/size first; never repartition). Keep a copy of the base image
   to restore the original TWRP.
2. In recovery: `b2l-ios status`, read-only `b2l-ios fsck system|userdata`,
   read-only `b2l-ios mount ...`, then `b2l-ios flash boot` with a known image
   and verify the readback.
3. Building the OrangeFox `fox_12.1` tree with the device-tree files remains an
   option when an AOSP checkout is available; the repacked TWRP image is the
   immediate test vehicle.
4. SYSTEM/USERDATA HFS+ images still require the 23G90 DMGs (IPSW not
   downloaded yet).