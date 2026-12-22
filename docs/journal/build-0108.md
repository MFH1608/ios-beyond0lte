# Build 0108: fix b2l-ios filesystem detection on TWRP busybox

The repacked recovery from build 0107 was flashed by the user and booted:
TWRP UI, terminal, HFS+ kernel and `/sbin/{b2l-ios,fsck.hfsplus,mkfs.hfsplus}`
are present. Testing from the TWRP terminal exposed a bug in `b2l-ios`.

## Bug

TWRP's `od` is busybox, which only accepts the old option set:

```
Usage: od [-aBbcDdeFfHhIiLlOovXx] [FILE]
```

`magic_hex` used `od -An -tx1`, so it printed the usage text instead of hex and
`fs_type` returned `unknown` (seen in `b2l-ios status` for userdata). As a
result `is_hfs` would refuse valid HFS+/HFSX volumes and the magic guards could
not identify ext4/f2fs either.

## Fix

`magic_hex` now prefers toybox `xxd -p -l LEN -s OFFSET FILE`, falls back to
`hexdump -v -e '1/1 "%02x"'`, and only then to `od`. `fs_type` also recognizes
an Android boot image (`ANDROID!` at offset 0) so `b2l-ios status` reports
`boot` clearly. The `od` path remains only as a last resort for environments
whose `od` supports `-An -tx1`.

Verified on the host against the backups:

- `boot.img` offset 0, 8 bytes -> `414e44524f494421` (`Android boot image`)
- `system.img` offset 1024 -> `807a` (not HFS), offset 1080 -> `53ef` (ext4)
- `recovery.img` offset 1024 -> `0000` (not a filesystem)

## Repacked image

Re-ran `recovery/repack-image.sh` on the same TWRP 3.7.0_9-2 base:

| Item | Value |
|---|---|
| `out/recovery/recovery.img` | 67,633,152 bytes |
| SHA-256 | `7118ac83deeb2cf37243fb2a3435f234ebf181f9828c8b8776a74efed561fcec` |
| `b2l-ios` | 13,042 bytes, sha256 `5103b5bf11407f3465c0623b58a8a61ff1ba71139422711a2f1b205e7f8c4782` |
| Kernel | unchanged, `2e4f39a7ef587e70f0290277f72f501b3afa25c864addd1ef23b4592a70caec7` |
| Payload / padding | 58,597,376 / 9,035,776 bytes |

## ADB status from the phone

The TWRP terminal screenshot showed the phone side is healthy:

```
/sys/class/udc: 10c00000.dwc3
adbd: PID 5201 root /sbin/adbd --root_seclabel=...
persist.sys.usb.config = adb
sys.usb.config        = mtp,adb
sys.usb.configfs      = 1
sys.usb.controller    = 10c00000.dwc3
sys.usb.ffs.ready     = 1
sys.usb.ffs.mtp.ready = 1
sys.usb.state         = mtp,adb
```

The battery was charging from USB, but the host `lsusb` did not show any
Samsung/Google device. Since `adbd`, the UDC and the USB gadget state are all
up, the failure is on the cable/port/host side (charge-only cable, hub, or the
phone was on a charger), not in the recovery kernel or ramdisk. To confirm,
plug it into the laptop with a data cable and check `lsusb` for `04e8`; if it
still does not appear, `cat /sys/class/udc/10c00000.dwc3/state` should read
`configured`.

## Next

1. Flash `out/recovery/recovery.img` (build 0108) to the recovery partition so
   `b2l-ios` has the fixed filesystem detection.
2. Re-run `b2l-ios status`: `boot` should show `Android boot image`, `system`
   `ext4 (Android)`, and `userdata` its real Android filesystem.
3. Connect with a data cable and verify `lsusb`/`adb devices`; then use the
   read-only checks and guarded flash path.
