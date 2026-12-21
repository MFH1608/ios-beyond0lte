# Build 0106: iOS-aware recovery prepared (kernel, HFS+ tools, guards)

Recovery preparation for `beyond0lte`; the phone itself is unchanged. Nothing
was flashed and no partition table/GPT/`recovery.fstab` was modified. The
OrangeFox recovery build and the phone-side tests are still pending.

## Result

| Item | Value |
|---|---|
| Kernel | LineageOS `android_kernel_samsung_exynos9820` at `a412cfaf86b980ce35cae96a35f678c8ea551575`, `exynos9820-beyond0lte_defconfig` + HFS+ fragment |
| Compiler | clang 23.1.7, LLD 23.1.7 (system toolchain) |
| Version | `4.14.356-openela-rc1 #1 SMP PREEMPT`, built 2026-12-21 21:46 WIB |
| `out/recovery/Image` | 47,114,264 bytes, sha256 `2e4f39a7ef587e70f0290277f72f501b3afa25c864addd1ef23b4592a70caec7` |
| Shipped `prebuilt/Image` | 47,089,688 bytes, i.e. the new kernel is 24,576 bytes larger |
| Recovery partition | 67,633,152 bytes, leaving 20,518,888 bytes for kernel + ramdisk |
| `mkfs.hfsplus` | 77,384 bytes, sha256 `3153c7293cee2be68a2d740c60a8e93327eefd479f4e313939d380c3e765ab6c` |
| `fsck.hfsplus` | 288,360 bytes, sha256 `afdc524e4125a48006ffe9cae54f4f90dce2b03c8b81ac3911107e667a95641d` |

`extract-ikconfig` on the built `Image` reports:

```
CONFIG_HFSPLUS_FS=y
CONFIG_HFSPLUS_FS_POSIX_ACL=y
CONFIG_NLS_UTF8=y
```

`System.map` contains `hfsplus_fill_super`, and `fs/hfsplus/built-in.o` was
produced, so HFS+/HFSX is built into the recovery kernel, not a module. The
static tools are aarch64 ELF, statically linked and stripped, so they need no
libraries in the recovery ramdisk.

The `Image` size is close to the shipped one (+24 KiB); the ramdisk must still
fit in the remaining 20.5 MB. That is checked when the OrangeFox image is built.

## Build problems fixed

1. **GNU make 4.4 hang.** Make 4.3 was built and installed under
   `~/.local/make-4.3`; `build-image.sh` now auto-selects it and refuses to
   continue with make >= 4.4 (GNU bug #64746).
2. **Missing `bc`.** Built GNU bc 1.07.1 at `~/.local/bin/bc`; the 1.07.1
   `libmath.h` generator needed its `fix-libmath_h` script rewritten (the
   original uses `ed`, which was not installed).
3. **`scripts/extract-cert` link failure.** OpenSSL 3.6 removed the `ENGINE_*`
   API used by 4.14. The fragment now disables
   `CONFIG_SYSTEM_TRUSTED_KEYRING` and `CONFIG_FS_VERITY_BUILTIN_SIGNATURES`;
   recovery does not use either.
4. **Stale in-source generated headers.** An earlier in-tree `headers_install`
   left `arch/arm64/include/generated/uapi/asm/*` and `include/generated/*` in
   the kernel source. VPATH then found those instead of generating them into
   the `O=` tree, so `asm/types.h` was missing. Re-extracting the pinned source
   fixed it; the build now uses a clean tree plus `out/recovery/kernel`.
5. **Clang 23 `-Wunused-but-set-global`.** `bcmdhd_101_16/dhd_debug.c` failed
   because its Makefile appends `-Wall -Werror` after `KCFLAGS`. The build
   script disables the warning tree-wide and removes `-Werror` for that single
   object (`CFLAGS_REMOVE_dhd_debug.o`).
6. **4.14 object name.** The verification step checked
   `fs/hfsplus/built-in.a`; 4.14 produces `built-in.o`. It now accepts either.

## Added

- `recovery/kernel/{hfsplus.fragment,build-image.sh}`
- `tools/host/linux/build-recovery-tools.sh` (Zig musl static aarch64 build)
- `recovery/root/system/bin/b2l-ios` (guarded `status`/`fsck`/`mount`/`flash`)
- `recovery/install-to-devicetree.sh`
- `recovery/README.md`, `recovery/devicetree/README.md`, `docs/recovery.md`
- `.gitignore` entries for the generated recovery binaries/Image

Installing into a device-tree checkout was smoke-tested with a throwaway
directory: it copies `b2l-ios`, both HFS+ tools, the kernel and optionally
writes `twrp.dependencies`.

## Not done

- The full OrangeFox `recoveryimage` was not built: the `fox_12.1` tree is not
  checked out on this host.
- No recovery, BOOT, SYSTEM or USERDATA partition was written.
- SYSTEM/USERDATA HFS+ images still need the decrypted 23G90 DMGs; the IPSW
  download was skipped earlier.

## Next

1. `recovery/install-to-devicetree.sh ~/fox_12.1/device/samsung/beyond0lte --kernel out/recovery/Image --dependencies`
2. `mka adbd recoveryimage`; verify the image is <= 67,633,152 bytes.
3. Only with explicit approval, flash the recovery and run `b2l-ios status`,
   read-only `fsck` and `mount` before any write. This is separate from the
   guarded BOOT/SYSTEM/USERDATA flash kit.