# Build 0104: boot-12 reaches the HFS root lookup (expected on BOOT-only flash)

## Device result for boot-12

Flashing `out/beyond0lte-boot-12/boot.img` with Heimdall got past the platform-expert panic: XNU now
initializes the platform expert, CPU and UFS. The next panic is:

```
B2L PANIC FORMAT: B2L UFS: requested HFS root unavailable: %d
B2L UFS: requested HFS root unavailable: 6 @IOKitBSDInit.cpp:810
```

`B2L FIRST` lines show CPU 1..5 at stage 18 and CPU 6..7 at stage 17, i.e. the secondary CPUs are in
their idle/slave loop; the boot CPU reached the BSD root lookup.

## Meaning

Error 6 is `ENXIO` from `b2l_ufs_root_device()` (`drivers/ufs/b2l_ufs_disk.c`). It is returned when no
validated, writable HFS+/HFSX SYSTEM view has been selected. The loader passes `rd=b2l-system`, so
`b2l_probe_selected()` reads the unique `SYSTEM` GPT partition (sda25) and requires a valid HFS+/HFSX
volume header with valid geometry. The phone still has its stock Android ext4 SYSTEM partition (the
backup `system.img` at `/home/fikry/Downloads/b2l-backup-20261221_143922/` has signature `0x53ef` at
offset 1080, i.e. ext4-family). A BOOT-only flash cannot boot iOS; the HFS+ root is on SYSTEM (and the
32 GiB HFS+ data image on USERDATA).

The earlier boot-11 panic was fixed: the kernel binary of boot-12 contains
`IONameMatch = 'samsung,beyond0lte'` and `samsung,beyond0lte-display`, and the platform expert now
starts.

## Required local images (not in this repository)

- Decrypted iPhone17,2 23G90 `OS.dmg`, `SystemOS.dmg`, `AppOS.dmg` (Apple binaries; never committed).
- A Linux/WSL host with root, `apfs-fuse`, `hfsprogs` (`mkfs.hfsplus`, `fsck.hfsplus`), a kernel with
  HFS+ (or `HFSPLUS_KO`), `cc`, `python3`.
- `tools/host/linux/build-ios-root.sh` builds `out/ipsw/ios26-userdata.hfs.img` (32 GiB, journaled,
  case-sensitive HFS+).
- `GRAPHICS_DIR=out/graphics tools/host/linux/build-system-image.sh` builds
  `out/system/beyond0lte-system.img` (5,976,883,200 bytes, HFS+ cache + 16 MiB log region), and the
  same root image is flashed as `userdata.img` (32 GiB HFS+ inside 119,126,622,208 bytes).

None of those inputs are present on this host (no IPSW/DMG, no `mkfs.hfsplus`, no `apfs-fuse`, no
HFS+ module, no root). The phone's backup `system.img` is the Android ext4 image and must not be
flashed as the iOS root.

## Next

Obtain the decrypted 23G90 images (or prebuilt HFS+ `system.img` and `userdata.img`) and build/flash
SYSTEM (`sda25`) and USERDATA (`sda31`) with the guarded tools, keeping BOOT at boot-12.
