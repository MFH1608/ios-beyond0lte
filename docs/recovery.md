# iOS-aware OrangeFox recovery (optional)

The host flash kit (`tools/flash-kit/`) already writes BOOT/SYSTEM/USERDATA
through `adb` in TWRP. This document covers an **optional** recovery rebuild
that can also mount, check and flash the B2L HFS+/HFSX volumes from the phone
itself, based on the OrangeFox trees:

- `MFH1608/android_device_samsung_beyond0lte-ios` (`fox_12.1`)
- `MFH1608/android_device_samsung_exynos9820-common-ios` (`fox_12.1`)

The recovery is still Linux. It does not run iOS, and it cannot flash an IPSW.
It prepares and inspects the partitions that the XNU/UEFI loader boots from.

## What the shipped recovery lacks

The prebuilt `Image` in the beyond0lte fork comes from LineageOS 23.2
(`a412cfaf86b9`, `exynos9820-beyond0lte_defconfig`). Extracting its config with
`scripts/extract-ikconfig` shows:

```
CONFIG_MODULES=y
CONFIG_FUSE_FS=y
# CONFIG_HFSPLUS_FS is not set
# CONFIG_HFS_FS is not set
```

So the current recovery can write raw images with `dd`, but cannot mount or
`fsck` the HFS+/HFSX filesystems used by B2L. That is the only hard blocker; the
OrangeFox partition layout and UI already work.

## Added here

| Path | Purpose |
| --- | --- |
| `recovery/kernel/hfsplus.fragment` | `CONFIG_HFSPLUS_FS=y`, `CONFIG_HFSPLUS_FS_POSIX_ACL=y`, `CONFIG_NLS_UTF8=y` |
| `recovery/kernel/build-image.sh` | Downloads/uses the pinned kernel, merges the fragment, builds `Image`, verifies HFS+ is built-in |
| `tools/host/linux/build-recovery-tools.sh` | Cross-builds static aarch64 `mkfs.hfsplus`/`fsck.hfsplus` from hfsprogs and `b2l-dm` with Zig's musl |
| `recovery/root/sbin/b2l-ios` | `status`, `fsck`, `mount`, `umount`, guarded `flash` |
| `recovery/dm/b2l-dm.c` | Static device-mapper helper mapping the exact HFS+/HFSX volume size for fsck/mount |
| `recovery/install-to-devicetree.sh` | Copies the ramdisk files, optional kernel and dependency update into a device tree |
| `recovery/repack-image.sh` | Replaces the kernel and adds the tools to an existing TWRP/OrangeFox `recovery.img` without an AOSP build |
| `recovery/devicetree/README.md` | What does and does not need changing in the OrangeFox forks |

No `device.mk`, `recovery.fstab`, partition table or GPT change is required.
One `BoardConfig.mk` line is required, because AOSP only copies
`<dir>/recovery/root` for directories named in `TARGET_RECOVERY_DEVICE_DIRS`:

```make
TARGET_RECOVERY_DEVICE_DIRS += $(DEVICE_PATH)
```

The common `BoardConfigCommon.mk` lists only `$(COMMON_PATH)`, so without this
line the build silently drops `recovery/root/sbin/{b2l-ios,b2l-dm,mkfs.hfsplus,fsck.hfsplus}`
from the ramdisk. The copy also clears their executable bits, so
`BoardConfig.mk` additionally runs a `BOARD_RECOVERY_IMAGE_PREPARE` loop that
`chmod 0755`s the four files before `mkbootfs`. The beyond0lte fork has both
blocks, and `recovery/install-to-devicetree.sh` adds them to older checkouts.

## GitHub Actions build

`.github/workflows/build-recovery.yml` builds the full OrangeFox image on a
runner, using the same `slimhub`/swap/`orangefox_sync.sh --branch 12.1` pattern
as `R0Xofficial/Recovery-Builders`. It is manual (`workflow_dispatch`):

| Input | Meaning |
| --- | --- |
| `kernel` | `corsicanu-4.14.113-hfs`, `lineage-4.14.356-hfs`, or the device tree's `prebuilt/Image` |
| `include_hfs_tools` | cross-build and install `mkfs.hfsplus`/`fsck.hfsplus`/`b2l-dm` plus `b2l-ios` |
| `device_tree_branch` | branch of `MFH1608/android_device_samsung_beyond0lte-ios`, normally `fox_12.1` |

The default kernel is `corsicanu/android_kernel_samsung_universal9820` at
`55f042627` (`4.14.113`), the same kernel as the stock TWRP image whose ADB/USB
enumeration works. It is rebuilt with the HFS+ fragment. The workflow installs
the cross binutils, passes `CROSS_COMPILE=aarch64-linux-gnu-` and
`PLATFORM_VERSION=12`, fixes the old kernel's `CLANG_FLAGS --prefix` so clang
invokes `aarch64-linux-gnu-as`, and drops bcmdhd's `-Werror` so clang 18/23
warnings do not abort the vendor tree. It also mirrors firmware `.bin`/`.fw`
files into the `O=` tree before building, because kbuild only regenerates
missing ones from `.ihex` and the generated `.gen.S` `.incbin` paths are
relative to the object tree. The `4.14.356` option is kept only for
comparison; that kernel previously broke USB enumeration in recovery.

`recovery.img` and its SHA-256 are uploaded only inside
`beyond0lte-ios-recovery.7z`, encrypted with 7z AES-256 and encrypted file
names using the `B2L_ARTIFACT_PASSWORD` repository secret. Nothing is flashed:

```sh
gh run download <run-id> --repo MFH1608/ios-beyond0lte -D recovery-dl
7z x -p"$(cat ~/.config/b2l-artifact-password)" -orecovery-dl \
  recovery-dl/*/beyond0lte-ios-recovery.7z
sha256sum recovery-dl/recovery.img
```

The workflow caches the built corsicanu/Lineage kernels (keyed on the HFS+
fragment and `build-image.sh`) and the static HFS+ tools/`b2l-dm` (keyed on
`build-recovery-tools.sh` and `recovery/dm/b2l-dm.c`). When those inputs are unchanged, a full run skips
the kernel/tools downloads and compilation and goes straight to the OrangeFox
build. The OrangeFox sync/tree itself is still rebuilt on the runner, which is
the dominant cost (~30-40 minutes); do not use a full run to iterate on
`b2l-ios` or the tools.

### Fast local iteration (no AOSP build)

Once a working OrangeFox image exists (for example an Actions artifact), changes
to `b2l-ios`, `b2l-dm`, `mkfs.hfsplus`/`fsck.hfsplus` or the kernel can be tested by
repacking that image locally in seconds:

```sh
recovery/repack-image.sh out/recovery-ci-9/recovery.img \
  --kernel /path/to/extracted-kernel \
  --out out/recovery-ci-9/recovery-fixed.img
tools/host/verify-recovery-image.sh out/recovery-ci-9/recovery-fixed.img
```

`repack-image.sh` keeps the base header, dtbo and ramdisk entries, replaces the
four `/sbin` files with mode `0755`, replaces the kernel and recompresses the
ramdisk. A full OrangeFox Actions run is only needed when the device/common
BoardConfig, recovery root layout or AOSP-side recovery changes.

Flashing RECOVERY is outside the guarded flash kit and still needs explicit
approval plus a verified stock recovery backup.

For a downloaded image, verify it on the host before touching the phone:

```sh
tools/host/verify-recovery-image.sh recovery.img \
  --expect-sha256 "$(cut -d' ' -f1 recovery.img.sha256)"
```

It checks the size against 67,633,152 bytes, unpacks the kernel/ramdisk, requires
the static aarch64 HFS+ tools, `b2l-dm` and `b2l-ios`, checks the kernel's HFS+ driver,
and rejects HFS+/APFS entries in the main `recovery.fstab`. It never writes to
the phone.

## Host packages

The kernel is built with clang/lld + LLVM binutils and needs `bc` (timeconst.h),
`flex`/`bison` (dtc, genksyms), `perl`, and GNU make 4.3. On this CachyOS host
`bc` and make 4.3 were installed under `~/.local` (no root); the system had
`flex`, `bison`, `perl`, clang 23 and lld 23.

`CONFIG_SYSTEM_TRUSTED_KEYRING` and `CONFIG_FS_VERITY_BUILTIN_SIGNATURES` are
turned off in the fragment. Recovery does not use them, and with them on the
build also compiles `scripts/extract-cert`, which no longer links against the
OpenSSL 3.6+ package on this host (`ENGINE_*` was removed).

Clang 23 also adds `-Wunused-but-set-global` and treats C99 implicit `int` /
prototype-less functions as diagnostics in old vendor code. `build-image.sh`
probes and disables only the flags the selected compiler knows. The Lineage
bcmdhd Makefile appends `-Wall -Werror` after `KCFLAGS`, so the script removes
`-Werror` for `dhd_debug.o`; the corsicanu tree additionally needs
`KERNEL_DROP_BCMDHD_WERROR=1`, which drops `-Werror` from the bcmdhd Makefile
for the whole driver.

## Kernel

```sh
# system clang/ld.lld/llvm-* by default
recovery/kernel/build-image.sh
# or the same AOSP clang used for the LineageOS build
AOSP_CLANG=/path/to/prebuilts/clang/host/linux-x86/clang-r563880/bin \
  recovery/kernel/build-image.sh
```

The kernel Makefile is 4.14 and must be driven by **GNU make 4.3**. Make 4.4
exports recursive variables to `$(shell ...)` too (GNU make bug #64746), and
`KERNELRELEASE`/`ANDROID_VERSION` then expand exponentially during parsing: the
build appears to hang before compiling anything. With make 4.4 or newer,
`build-image.sh` auto-selects `~/.local/make-4.3/bin/make` if present and
otherwise stops with the instructions below. On this Arch/CachyOS host (make
4.4.1) make 4.3 was built locally:

```sh
curl -fLO https://ftp.gnu.org/gnu/make/make-4.3.tar.gz
tar xf make-4.3.tar.gz && cd make-4.3
./configure --prefix="$HOME/.local/make-4.3" && make -j"$(nproc)" && make install
cd -
MAKE_BIN="$HOME/.local/make-4.3/bin/make" recovery/kernel/build-image.sh
```

The script:

1. fetches `LineageOS/android_kernel_samsung_exynos9820` at
   `a412cfaf86b980ce35cae96a35f678c8ea551575` (unless `KERNEL_SRC` is set),
2. runs `exynos9820-beyond0lte_defconfig`, appends
   `recovery/kernel/hfsplus.fragment` and `olddefconfig`,
3. refuses to continue unless `.config` keeps `CONFIG_HFSPLUS_FS=y` and
   `CONFIG_NLS_UTF8=y`,
4. builds `Image` and checks `fs/hfsplus/built-in.o` and
   `hfsplus_fill_super` in `System.map`,
5. copies the result to `out/recovery/Image`.

`prebuilt/dtbo.img` is unchanged. The recovery partition is 67,633,152 bytes;
the generated `Image` and the existing ramdisk must still fit. The first build
(2026-12-21, clang 23.1.7) produced a 47,114,264-byte `Image`, 24,576 bytes
larger than the shipped `prebuilt/Image`, leaving 20,518,888 bytes for the
ramdisk. See `docs/journal/build-0106.md`.

## Static HFS+ tools

```sh
tools/host/linux/build-recovery-tools.sh
# -> out/recovery/root/sbin/{mkfs.hfsplus,fsck.hfsplus}
```

These are aarch64 static ELF binaries (musl + compiler-rt, no shared libraries),
built from `diskdev_cmds-540.1.linux3` with the Fedora patches plus local fixes:

- HFSX `kHFSHasFolderCountMask` is set on Linux, as macOS does, otherwise
  `fsck.hfsplus` rejects a `mkfs.hfsplus -s` volume;
- the OpenSSL SHA-1 used to seed the volume UUID is replaced with a small
  built-in SHA-1;
- minimal `uuid_t`/`uuid_string_t` types replace libuuid;
- `__P`, `u_char`, `__va_copy` and `VERSION` compatibility for musl.

Zig is used only as a cross compiler (`zig cc -target aarch64-linux-musl`);
the wheel is cached in `~/.cache/b2l-recovery/zigvenv` when `zig` is not
installed.

## Repack an existing recovery image

When an OrangeFox/AOSP build tree is not available, the existing TWRP/OrangeFox
image can be repacked with the new kernel and tools in a few seconds:

```sh
recovery/repack-image.sh /path/to/base-recovery.img
# -> out/recovery/recovery.img (67,633,152 bytes, padded)
```

`repack-image.sh` uses `unpack_bootimg`/`mkbootimg` from the host, keeps the
base header (offsets, cmdline, `os_version`, `recovery_dtbo`) and ramdisk,
replaces the kernel, adds `/sbin/b2l-ios`, `/sbin/b2l-dm`, `/sbin/mkfs.hfsplus`
and `/sbin/fsck.hfsplus` (TWRP's recovery binaries live in `/sbin`), recompresses
the LZMA ramdisk and verifies the result by unpacking it again. It refuses an
image larger than the recovery partition and pads the rest with zeros. The
script does not flash anything.

## Install into the device tree

```sh
recovery/install-to-devicetree.sh ~/fox_12.1/device/samsung/beyond0lte \
  --kernel out/recovery/Image --dependencies
```

Then build the recovery as usual:

```sh
cd ~/fox_12.1
export FOX_BUILD_DEVICE=beyond0lte
source build/envsetup.sh
lunch twrp_beyond0lte-eng
mka adbd recoveryimage
```

## On the phone

```sh
b2l-ios status          # model, sda14/sda25/sda31, HFS/ext4/f2fs, mounts
b2l-ios fsck system     # fsck.hfsplus -f -n on the exact HFS volume, read-only
b2l-ios mount system    # read-only at /mnt/b2l-ios/system
b2l-ios umount system
b2l-ios flash system /external_sd/system.img
```

### Why `b2l-dm` is needed

SYSTEM is an HFS+ volume followed by a 16 MiB persistent log region, and the
current USERDATA partition is larger than its 32 GiB HFSX root. Both `fsck_hfs`
and the Linux `hfsplus` driver expect the alternate volume header at the end of
the block device, so on the raw partition they report `invalid secondary volume
header` / `Volume header needs minor repair`. `b2l-ios` therefore asks
`b2l-dm` to create a device-mapper linear mapping of exactly
`blockSize * totalBlocks` bytes (read-only for `fsck ... check`/`mount ... ro`,
read-write only for confirmed repair/rw mount), runs `fsck.hfsplus`/`mount` on
that mapping, and removes it on umount. No partition or GPT metadata is
changed. Loop devices over the UFS block device fail with I/O errors on this
kernel, hence device-mapper.

Repair and read-write mounts are opt-in:

```sh
B2L_CONFIRM_REPAIR=yes b2l-ios fsck userdata repair
B2L_CONFIRM_RW=yes     b2l-ios mount userdata rw
```

The Linux `hfsplus` driver does not replay the HFS+ journal. The B2L firmware
owns these volumes; mount read-write only after a clean unmount, and prefer the
read-only mount for inspection.

## Guards

`b2l-ios` is deliberately narrow:

- only `boot`, `system`, `userdata` are accepted, resolved through
  `/dev/block/by-name` and checked against `/dev/block/sda14`, `sda25`, `sda31`
  and their exact sizes (57,671,680 / 5,976,883,200 / 119,126,622,208 bytes);
- model must be `SM-G970F` by default (`B2L_MODEL` overrides; the beyond0lte
  variants are accepted with `B2L_ALLOW_MODEL=1`);
- a mounted partition is never written;
- `boot` requires the Android `ANDROID!` magic, `system`/`userdata` require an
  HFS+/HFSX volume header at offset 1024 and 4 MiB alignment, so an Android
  ext4/f2fs image cannot be written by mistake (`B2L_ALLOW_ANY_IMAGE=yes`
  bypasses this only when explicitly set);
- large images are written in verified 256 MiB chunks; a chunk that already
  matches is skipped, so an interrupted flash can be rerun;
- every written chunk is read back through `drop_caches` and compared by
  SHA-256; `boot` is hashed end to end;
- no command can repartition, change GPT, or name EFS/keydata/keyrefuge.

The host kit remains the primary flashing path; `b2l-ios flash` is for recovery
images stored on external SD/USB, where pushing a 5.9 GiB image through `adb`
and `/tmp` is impractical.

## Test plan

1. Build the tools and kernel, then either repack an existing recovery image
   (`recovery/repack-image.sh`) or install into the device tree and build the
   OrangeFox image; check the size stays at or under 67,633,152 bytes.
2. Only with explicit approval, flash the built recovery image to the phone's
   recovery partition using Heimdall/TWRP (verify the recovery partition name
   and size first; never repartition). This is separate from the guarded
   BOOT/SYSTEM/USERDATA flash kit.
3. In recovery, before any write:
   - `b2l-ios status` must report `HFSX (case-sensitive)` for USERDATA and
     `HFS+` for SYSTEM once the iOS images are flashed;
   - `b2l-ios fsck system` and `b2l-ios fsck userdata` must complete on the
     exact-volume device-mapper mapping (SYSTEM should be clean);
   - mount read-only and list the root;
   - try `b2l-ios flash boot` with a known boot image and verify the readback.
4. Only then use `b2l-ios flash system`/`userdata` for a real image, or keep
   using the host chunked flasher.

Until that sequence is run on the phone, the recovery build is prepared but not
device-validated.