# APFS backport from HakiOS (dependency map)

Source: [`oosexgang/hakios-xnu-kernel`](https://github.com/oosexgang/hakios-xnu-kernel),
branch `common`, commit `af2c28996adea7dabcc63fe323a8170e1e8b9dd3` (2026-12-19).

Our kernel and that branch use the same Apple XNU upstream commit
(`ac9718fb1af618d5ce8678d0dc6e8a58f252216f`, `xnu-12377.121.6`), so the
backport is against the same VFS/kernel APIs.  It is **not** a root-filesystem
switch: the S10e remains on HFS+ until the APFS path is validated separately.

## Dependency map

| Upstream piece | Where it lands in our tree | What we changed here |
| --- | --- | --- |
| `fs/apfs/**` | `bsd/miscfs/apfs/**` (`fs/apfs` added to `kernel/places`) | Imported 41 source/header files unchanged (includes libdeflate and libzbitmap sources compiled into `apfs_deflate.c` / `apfs_zbitmap.c`). |
| `kernel/patches/0001-build.patch`: `bsd/conf/files` | `kernel/patches/build.patch` | Added the 12 `optional apfs` source entries and `bsd/vfs/b2l_apfs_support.c`. |
| `kernel/patches/0001-build.patch`: `bsd/conf/Makefile.arm64` | `kernel/patches/build.patch` | Added `apfs_deflate.o_CFLAGS_ADD += -idirafter $(shell $(CC) -print-resource-dir)/include` for libdeflate's ARM headers (same machine fragment as HakiOS). |
| `kernel/patches/0001-build.patch`: `config/MASTER` (`options APFS`) | `kernel/overlay/config/MASTER.arm64.b2l` and `MASTER.arm64.b2l.MacOSX` | Added `options APFS` to both B2L configs. |
| `kernel/patches/0007-vfs.patch`: `bsd/vfs/vfs_conf.c` | `kernel/patches/apfs.patch` | Registered `apfs` and its read-only/read-write vnode op descriptors. `vfc_mountroot` is deliberately **NULL**: APFS is mountable by name, but does not compete with the existing HFS+ root mount. |
| `arch/arm64/kernel/vm_bsd.c`: `hakios_vm_privileged()` | `kernel/overlay/bsd/vfs/b2l_apfs_support.c` | Added the one helper APFS `apfs_rw_pageout()` calls. It returns whether the current thread has `TH_OPT_VMPRIV`, matching the VM's pageout-predicate contract. |
| `kernel/patches/0004-mach.patch`: `osfmk/kern/thread.c` `thread_runnable_and_run_self()` | `kernel/overlay/bsd/vfs/b2l_apfs_support.c` | Added the lock-statistics helper `apfs_vnops.c` calls (runnable/on-CPU time from `runnable_timer` and `recount_current_thread_time_mach()`), keeping it in the APFS bridge instead of patching `thread.c`. |
| `fs/ramfs`, `board/apfs_check.c`, `mdevgetkernelrange`, `root_apfs=`/`var_apfs=` | Not imported | Only needed by HakiOS's RAM-disk/root layout and diagnostics. The APFS driver does not reference them; the `apfs_root_c`/`apfs_root_v` boot args still exist in `apfs_mountroot()` but that path is not wired as the root mount here. |
| `tools/apfs/**` | `tools/apfs/**` | Imported host tools/tests, adapted from HakiOS `userland/` paths to this repository (`fs/apfs` source, `build/apfs` output). HakiOS phone/QEMU benchmark scripts are not imported. |

## Deliberately not wired yet

- `vfc_mountroot = apfs_mountroot` and `apfs_root_c` / `apfs_root_v`: left off
  so the existing S10e HFS+ root path cannot regress because of APFS probe
  ordering.  APFS can be mounted explicitly by name (read-only or with `,rw`
  on a disposable image/partition).
- Root switching, native installer migration, and APFS-specific boot-arg
  registration (`root_apfs=`, `var_apfs=`).
- `fs/ramfs` and the HakiOS `apfs_check` tool.

## Host validation tools

`tools/apfs/` builds the kernel APFS reader/writer as host programs from `fs/apfs`:

- `tools/apfs/build-tool.sh [OUT]` builds `apfs-tool` (`info`, `ls`, `stat`, `cat`, `census`, `lookups`, `write`, `store`, `cfrace`) in `build/apfs/apfs-tool` by default.
- `tools/apfs/run-tests.sh [IMAGE]` checks `apfs_format.h` offsets, sparse-stream handling and `stream_fetch`, then compares the C reader with `apfs.py` on an image (reference checks against `darwin165/` are skipped when absent).
- `tools/apfs/mkapfs.py -o IMAGE VOL=DIR` creates test images; `tools/apfs/check-image.py`/`check-image.sh` verify them against the kernel reader and optional `apfsck` (clone/build only when that script is run).
- `tools/apfs/build-wtest.sh` and `write-tests.sh` exercise the in-place write path; `write-tests.sh` and `check-image.sh` need `apfsprogs`/`apfsck` and can also use `7z`.
- The reference data under `darwin165/` and the HakiOS `userland/` layout are not part of this repository.

## Validation checklist

1. `python3 tools/srctree.py kernel assemble` / `verify` on a build host.
2. Compile the B2L kernel on macOS + KDK (the kernel has not been compiled on
   this host; no Xcode/KDK is available here).
3. Boot the S10e normally and confirm the HFS+ root still mounts and existing
   subsystems are unchanged.
4. Mount a disposable APFS image/partition read-only first, then test `,rw`
   only on a scratch image.  Do not migrate USERDATA or change the default root
   until those pass.
