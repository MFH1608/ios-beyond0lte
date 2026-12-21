# Build 0105: Linux host prepared for the iOS root image build

The phone is unchanged (boot-12, SYSTEM still stock Android ext4). This journal covers the host
preparation requested after the boot-12 root-lookup panic; no Apple binaries are stored in the
repository.

## Host

CachyOS Linux x86_64, kernel `7.3.9-1-cachyos`, user `fikry`, no passwordless sudo. The build
scripts require root for loop mounts and `modprobe hfsplus`, so the agent installed only user-space
tools under `/home/fikry/.local/bin`; the root steps will be run by the user with `sudo`.

Installed/verified:

| Tool | Source | Result |
|---|---|---|
| `mkfs.hfsplus`, `fsck.hfsplus` | `diskdev_cmds-540.1.linux3` + Fedora patches + local HFSX fix | HFSX self-test OK |
| `apfs-fuse` | `sgan81/apfs-fuse` master + `lzfse` submodule | builds, links `libfuse3`/`z`/`bz2`, runs |
| `ipsw` 3.1.763 | `blacktop/ipsw` Linux x86_64 release | pure-Go AEA round trip OK |
| `cryptography` 51.0.1 | `uv venv ~/.local/share/b2l-venv` | optional fallback for `aea-key.py` |

HFS+ kernel module exists at
`/lib/modules/7.3.9-1-cachyos/kernel/fs/hfsplus/hfsplus.ko.zst`; it is not loaded yet, and the
builders run `sudo modprobe hfsplus`. `/dev/fuse` exists, 455 GiB free under `out/`.

## HFSX `HasFolderCount` fix

Unmodified Linux `newfs_hfs` has a `#if !LINUX` FIXME around `kHFSHasFolderCountMask`. A
case-sensitive `mkfs.hfsplus -s -J` volume therefore fails `fsck.hfsplus -f -n` with exit code 8:

```
HasFolderCount flag needs to be set (id = 2)
The volume B2LTEST was found corrupt and needs to be repaired.
```

That would make `tools/host/linux/build-ios-root.sh` fail at its final `fsck.hfsplus` step. The
local build enables the flag on Linux, as macOS does; after that, `mkfs.hfsplus -s -J` +
`hfs-journal-init.py` + `fsck.hfsplus -f -n` exits 0 (`appears to be OK`).
`tools/host/linux/build-hfsprogs.sh` reproduces the patched build.

## AEA decryption on Linux

`ipsw fw aea <file> -o <dir>` uses the public WKMS FCS key and a pure-Go AEA1 implementation when
`/usr/bin/aea` is absent. `ipsw fw aea` encrypt/decrypt round trip with an explicit key passed.
`tools/host/linux/prepare-ipsw.sh` extracts the three known 23G90 IPSW members
(`094-95611-090.dmg.aea` -> `OS.dmg`, `094-96846-092.dmg.aea` -> `SystemOS.dmg`,
`094-96441-094.dmg` -> `AppOS.dmg`) into `out/ipsw-23G90/` and checks the DMG magic.

The iPhone17,2 26.6.2 23G90 IPSW URL was confirmed from Apple's CDN via
`ipsw download ipsw --device iPhone17,2 --build 23G90 --urls`:

```
https://updates.cdn-apple.com/2026SummerFCS/a1dbd14a-9e9d-49b3-9af6-02286d68883f/iPhone17,2_26.6.2_23G90_Restore.ipsw
Content-Length: 11360650339 (~10.58 GiB), Accept-Ranges: bytes
```

It has not been downloaded yet.

## Added

- `tools/host/linux/build-hfsprogs.sh`: reproducible patched hfsprogs build into `PREFIX/bin`.
- `tools/host/linux/check-host.sh`: checks tools/module/FUSE/disk and runs HFSX + AEA self-tests.
- `tools/host/linux/prepare-ipsw.sh`: extracts/decrypts the three 23G90 DMGs with `ipsw`.
- `docs/build.md`: Linux host prep and `sudo env PATH="$HOME/.local/bin:$PATH"` instructions.

`tools/host/linux/check-host.sh` currently passes all checks.

## Next

1. Download the 23G90 IPSW (~10.6 GiB) and run `tools/host/linux/prepare-ipsw.sh`.
2. As root, run `tools/host/linux/build-ios-root.sh` (32 GiB USERDATA HFS+ root) and
   `GRAPHICS_DIR=out/graphics tools/host/linux/build-system-image.sh` (SYSTEM image).
3. Flash SYSTEM (`sda25`) and USERDATA (`sda31`) with the guarded tooling, keeping boot-12.
