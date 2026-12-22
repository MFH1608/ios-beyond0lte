# Build 0111: Linux build of the 23G90 iOS root and SYSTEM images

Both images were built on the Linux host from the decrypted 23G90 DMGs
(`out/ipsw-23G90/{OS,SystemOS,AppOS}.dmg`). Nothing was flashed; the phone
stays on stock TWRP with Android SYSTEM/USERDATA until explicit approval.

## USERDATA root: `out/ipsw/ios26-userdata.hfs.img`

`tools/host/linux/build-ios-root.sh` (run as root for the loop mount).

| Property | Value |
|---|---|
| Length | 34,359,738,368 bytes (32 GiB) |
| Format | Journaled HFSX, case-sensitive, volume `B2LIOSROOT` |
| Geometry | block 4096, 8,388,608 blocks, 2,988,451 free |
| sha256 | `09c1d038e2e6dc47f423e98ecf70361c65612920cba205dbab1a006824bb6d10` |
| fsck | `fsck_hfs` 540.1-Linux: volume appears to be OK |

Copied from the decrypted images:

- OS: 231,675 dirs, 241,348 files, 2,715 symlinks, 14,552,739,612 bytes.
- SystemOS cryptex: 846 dirs, 2,100 files, 2 symlinks, 6,379,407,859 bytes.
- AppOS cryptex: 147 dirs, 1,097 files, 12,175,619 bytes.

`prepare-ios-root.py` dry run, apply and verify passed (26.6.2 / 23G90; 117
cryptex fallback links, 9 launchd panic-on-crash renames, no Apple executable
modified, activation ARK skipped). PAC translation rewrote 41,502,070
convertible words across the 84 `dyld_shared_cache_arm64e*` files and the
standalone Mach-O files; the two B1L-0011 `nop-call` patches were applied and
the journal was initialized (offset 1,056,768, size 8,388,608) before fsck.

## SYSTEM: `out/system/beyond0lte-system.img`

`tools/host/linux/build-system-image.sh` with `GRAPHICS_DIR=out/graphics`.

| Property | Value |
|---|---|
| Length | 5,976,883,200 bytes (exact SM-G970F SYSTEM extent) |
| HFS+ volume | 5,960,105,984 bytes, Journaled HFS+, volume `B2LSYSTEM` |
| Geometry | block 4096, 1,455,104 blocks, 24,371 free |
| Log region | 16,777,216 bytes at offset 5,960,105,984, magic `B2LLOG01` |
| Native cache | 5,788,073,984 bytes, 235,517 slots, 2 inline extents |
| sha256 | `ecf58e66906781a0ddfb183f1c03cc29cf2f90b8d86ad37f284d3b94533a9ac7` |
| fsck (HFS portion) | OK; primary and alternate headers agree |
| Layout test | passes on the assembled image: 5,788,073,984 bytes, 2 extents, 5461/5461 original cells byte-identical, write/metadata guards hold |

The graphics set is 13 files, 42,534,913 bytes (`check-graphics-set.py`),
copied as `b2l-metal-v5`, `b2l-metal-v180`, `b2l-gl-v9`, `b2l-gl-v14`.
`fsck_hfs -fn` on the assembled file reports "volume header needs minor
repair" only because the 16 MiB log region after the volume moves the device
end away from the alternate volume header; the kernel's `b2l_hfs_open`
(`kernel/cache/CacheHfs.c`) reads the alternate header at
`blocks * block_size - 1024`, which the build script verifies.

## Linux fix in `scripts/grow-native-cache.py`

The first run failed after writing the 128 MiB backup: the script used
`fcntl(fd, 42, fstore_t)` (Darwin `F_PREALLOCATE`), which returns `EINVAL` on
Linux, so `b2l-cache.bin` was never grown. `preallocate()` now keeps the
Darwin call and uses `os.posix_fallocate()` elsewhere. Linux hfsplus has no
`fallocate`, so glibc falls back to writing zeros through the page cache and
grows the file; the script's explicit zero fill still follows. The fallback
was exercised on the host with an `LD_PRELOAD` shim returning `EOPNOTSUPP`
from `fallocate`: existing bytes stayed intact, the file grew to the requested
size, and the new tail read as zeros. The grow receipt recorded
134,217,728 -> 5,788,073,984 bytes, 5461 -> 235,517 slots, all 5461 original
cells byte-identical.

## Device state

Recovery is stock TWRP (`f101bf73…`) with ADB working (`RR8M20M904Z`); BOOT
still holds boot-12. SYSTEM and USERDATA are still the Android images. The
next step is flashing `system.img` and `userdata.img` with the guarded flash
kit (chunked writes, hash before/after, readback) after explicit approval.
