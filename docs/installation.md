# Installation

> [!WARNING]
> Writing the wrong partition can brick the phone or erase its EFS (IMEI, calibration). Make the backup below first and keep it off the build machine.

This scaffold targets the Exynos Galaxy S10e **SM-G970F** (`beyond0lte`) by default.
The same scripts support `B2L_BOARD=beyond1lte` (SM-G973F) and `beyond2lte`
(SM-G975F); the default guards and partition sizes match the measured SM-G970F
device dump (`docs/device-facts.md`).

## Requirements

- Galaxy S10e **SM-G970F** (`beyond0lte`), bootloader unlocked, TWRP with root ADB.
- `adb` (set `ADB` if it is not at the default path) and, if several devices are connected, `B2L_SERIAL`.
- The three images: `boot.img`, `system.img`, `userdata.img` (see [build.md](build.md), including the Linux/WSL builders under `tools/host/linux/` and the GPU userland `GRAPHICS_DIR`).
- The phone's live DTB installed locally for the firmware build (never commit it):

  ```sh
  scripts/install-live-dtb.py /path/to/recovery-dump   # contains dump/dtb/android.dtb or dtb/android.dtb
  scripts/extract-memory-profile.py /path/to/recovery-dump --ram-gb 6
  ```

  The DTB is copied to `boot/firmware/mu/overlay/Resources/DTBs/beyond0lte.dtb`
  (ignored by git). Use the 8 GiB profile only if you captured an 8 GiB S10e DTB.

## Steps

1. **Check the phone**: `tools/flash-kit/check-device.sh` verifies TWRP, root,
   `ro.boot.em.model = SM-G970F` and the target partitions
   (`boot` sda14 57,671,680; `system` sda25 5,976,883,200; `userdata` sda31 119,126,622,208).
2. **Back up**: `tools/flash-kit/backup-partitions.sh` saves EFS, boot, recovery,
   DTB/DTBO, vbmeta and the other critical partitions, with SHA-256 hashes
   (`BACKUP_DIR` selects the destination).
3. **Flash**: put the images in `IMAGES_DIR` (default `tools/flash-kit/images/`) and
   run `tools/flash-kit/flash-images.sh`. It writes only BOOT (`sda14`), SYSTEM
   (`sda25`) and USERDATA (`sda31`), checks model/block/size/mount state, hashes,
   and reads every write back. Use `tools/host/flash-chunked.sh` for the large
   userdata image:

   ```sh
   tools/host/flash-chunked.sh "$IMAGES_DIR/userdata.img" userdata /dev/block/sda31 119126622208
   ```
4. **Reboot** to the system. The `XnuLoader` boot menu appears first ([boot-menu.md](boot-menu.md)).

Partitions that must never be written are listed in
[tools/flash-kit/docs/partition-map.md](../tools/flash-kit/docs/partition-map.md).
The kit never repartitions the phone.

## Going back to Android

TODO: document the tested restore path (TWRP restore of the backed-up partitions, or
Odin with the stock SM-G970F firmware). Restoring through Odin has not been tested yet.
