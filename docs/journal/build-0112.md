# Build 0112: SYSTEM and USERDATA flashed; iOS 26.6.2 reaches the lock/home screen

## Flashes (guarded, hash verified)

| Target | Image | Size | sha256 | Method |
|---|---|---|---|---|
| SYSTEM `sda25` | `out/system/beyond0lte-system.img` | 5,976,883,200 | `ecf58e66906781a0ddfb183f1c03cc29cf2f90b8d86ad37f284d3b94533a9ac7` | 12 × 512 MiB chunks, `flash-chunked.sh` |
| USERDATA `sda31` | `out/ipsw/ios26-userdata.hfs.img` | 34,359,738,368 (of 119,126,622,208) | `09c1d038e2e6dc47f423e98ecf70361c65612920cba205dbab1a006824bb6d10` | 64 × 512 MiB chunks, `flash-chunked.sh` |

Every chunk was checked for the TWRP/model/by-name/size/unmounted guards, hashed
before and after transfer and read back from the device. Full-partition digests
after flashing matched both images exactly (SYSTEM 5,976,883,200 bytes; USERDATA
first 34,359,738,368 bytes). The trailing 87 GiB of USERDATA still holds the old
Android bytes and is outside the 32 GiB HFSX volume. BOOT remained boot-12.

Note on USERDATA chunking: the image is a sparse 32 GiB HFSX file whose free
space is zero, so 16 of the 64 chunks were already zero on the device and were
skipped as matching; 5 all-zero chunks where Android userdata still had data
were written and verified.

## Boot test with SYSTEM only

After flashing only SYSTEM, boot-12 handed off to XNU and the loader progress
panel stayed on screen (MAP READY, EBS RETURN, HANDOFF, CACHE CLEAN, MMU OFF,
KERNEL JUMP all green). The SYSTEM persistent log region was still pristine
(epoch 0, 0 records). This is expected: the loader passes `rd=b2l-userdata`, and
`b2l_ufs_aux_layout()` requires the selected root to be USERDATA, so with
USERDATA still Android ext4 `b2l_probe_selected()` selects no root and the
persistent log/cache setup returns early. The SYSTEM-only flash could not prove
further progress.

## Boot test with SYSTEM + USERDATA

After USERDATA was written and the phone rebooted, the loader handed off, the
Apple logo appeared, and the owner reports iOS 26.6.2 (23G90) reaching the
lock/home screen. The host still sees no USB device from iOS (no 05ac
enumeration, no `/dev/ttyACM*`), so the iOS-side USB serial/log transport is
not up yet.

## Device state

- BOOT: boot-12 (`da186f77…`, XnuLoader with `rd=b2l-userdata`, `-v`,
  `b2l_system_log=1`, `b2l_native_cache=1`, `b2l_userspace_bootstrap=1`).
- RECOVERY: stock TWRP (`f101bf73…`), ADB works in recovery.
- SYSTEM: HFS+ `B2LSYSTEM` with 5.8 GB native cache (2 inline extents), 13
  graphics files and the 16 MiB `B2LLOG01` persistent log region.
- USERDATA: 32 GiB Journaled HFSX case-sensitive `B2LIOSROOT` with the 23G90
  iOS root, cryptexes and PAC-translated dyld cache.
- Host images remain under ignored `out/`; no proprietary files are committed.

## Next

1. Bring up the iOS-side USB transport/serial log so the persistent console can
   be read live and userland services debugged without rebooting to TWRP.
2. Verify touch/display behavior on the lock screen and collect a persistent
   SYSTEM log after this boot (read-only from TWRP).
