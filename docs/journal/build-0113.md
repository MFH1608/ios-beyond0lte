# Build 0113: recovery HFS+ volume mapping validated on the phone

The iOS-aware OrangeFox recovery was flashed and tested with root ADB. Recovery
tools are installed executable (`/sbin/b2l-ios`, `/sbin/b2l-dm`,
`/sbin/mkfs.hfsplus`, `/sbin/fsck.hfsplus`), the kernel is corsicanu 4.14.113
with built-in HFS+, and the model reports SM-G970F in OrangeFox.

## What failed on the raw partitions

- `b2l-ios mount system` failed with `Invalid argument`; dmesg showed
  `hfsplus: invalid secondary volume header` and
  `hfsplus: unable to parse mount options` (the mount options list included
  non-HFS+ options).
- `fsck.hfsplus -f -n /dev/block/sda25` reported `Volume header needs minor
  repair`: `SVerify2.c` could not find the alternate VHB at the end of the
  partition, because the 16 MiB `B2LLOG01` log tail follows the 5,960,105,984
  byte HFS+ volume.
- USERDATA is also larger than its 32 GiB HFSX root (partition 119,126,622,208
  bytes; volume 34,359,738,368 bytes), so the same end-of-device lookup fails.
- `losetup -S` on the UFS block device returned I/O errors from the loop driver
  (`print_req_error: I/O error, dev loop0, sector 0`).

## Fix validated

`recovery/dm/b2l-dm.c` creates a device-mapper linear mapping of exactly
`blockSize * totalBlocks` bytes (read-only by default). `b2l-ios` creates it
for `fsck`/`mount` and removes it after the operation/umount. On the phone:

- `b2l-ios status`: SYSTEM `HFS+`, USERDATA `HFSX (case-sensitive)`,
  `b2l-dm: /sbin/b2l-dm`.
- `b2l-ios fsck system`: `The volume B2LSYSTEM appears to be OK.` (rc 0).
- `b2l-ios mount system` / `umount system`: mounted read-only, listed
  `b2l-cache.bin` (5,788,073,984 bytes) and the graphics directories.
- `b2l-ios mount userdata` / `umount userdata`: mounted read-only and listed
  the iOS root (`Applications`, `System`, `Library`, ...).
- `b2l-ios fsck userdata` (read-only): reports
  `Incorrect number of file hard links` (rc 8) after the iOS boot; not repaired
  without explicit approval.
- No `/tmp/b2l-dm-*` node or dm device remained after umount.

Also fixed in `b2l-ios`: mksh arithmetic is 32-bit on the recovery shell, so
image-size alignment/limits and 256 MiB chunk count now use `awk` (doubles)
instead of `$((...))`; otherwise images over 4 GiB overflowed. The device tree
hook now also chmods `b2l-dm`.

Flashed images and readback hashes:

- RECOVERY (`sda15`): `out/recovery-ci-9/recovery-dm.img` (67,633,152 bytes),
  sha256 `9f9202e110ee64d77bb93c186f1a52f5a53c9a44a094b2a0763b2b876372d1d8`,
  readback matched.
- BOOT (`sda14`): `out/beyond0lte-boot-17/boot.img` (touch poll fix +
  `b2l_single_volume`), sha256
  `1e13b91083411ef4d5a2eb5e8ef958694d3cd52d54c4370b974942613511032e`,
  readback matched.

After rebooting into recovery, `/sbin/b2l-ios` and `/sbin/b2l-dm` hashes match
the host artifacts and are mode `0755` in the ramdisk. Re-ran read-only
`b2l-ios fsck system` (OK, rc 0) and `b2l-ios mount system` / `umount system`
(listed `b2l-cache.bin` and graphics directories); no dm node, dm device or
mount remained afterwards.
