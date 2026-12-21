# boot/firmware — UEFI firmware (Mu-Silicium) hosting XnuLoader

- `mu/` : SPDX-tagged patches against Mu-Silicium `a8ca6f0d` (`patches/`) plus added files (`overlay/`):
  `beyond2ltePkg` (S10+ reference), `beyond1ltePkg` (S10), `beyond0ltePkg` (S10e, this fork's
  default), `B2LTouchDxe`, `B2LSehDxe`, `B2LGicSusDxe`, logo HakiOS.
- `mu-basecore/` : our change to the `Mu_Basecore` `762a65da` submodule (`ArmGicV2Dxe.c`).
- `python3 tools/srctree.py boot/firmware/mu assemble` rebuilds the tree; `export` writes changes back.

## beyond0ltePkg (Galaxy S10e, SM-G970F)

Derived from `beyond2ltePkg` with `scripts/make-board-platform.py --board beyond0lte`, then committed
under `mu/overlay/Platforms/Samsung/beyond0ltePkg`:

- platform `beyond0lte`, GUID `7F0C2B5A-9E4D-4A31-8B60-0B3E0D0E70F1`, SMBIOS `Galaxy S10e` /
  `Galaxy_S10e_beyond0lte`, framebuffer 1080x2280;
- hardware sources unchanged from the corrected S10+ map: UFS, HSI2C10 `sec_ts` at 0x48
  (`sec,max_coords = <0x1000 0x1000>`, same on the S10e live DT), GPA keypad, PMIC, DECON;
- `Library/MemoryMapLib/MemoryMapLib.c` keeps the display reservation at 0xCA000000 (same
  `s3cfb.bootloaderfb=0xCA000000` on the live S10e) and the 4 MiB FD at 0xC9000000.

## DTB (not in git)

`Resources/DTBs/{board}.dtb` is the phone's own merged DTB appended to the BOOT image (S-Boot
verifies it). It contains device-specific values (and is a binary), so it is ignored by git:
install your own dump with `scripts/install-live-dtb.py <dump-dir-or-dtb>` (B2L_BOARD selects
the board, default `beyond0lte`). `beyond2lte.dts` is the upstream reference text; the S10/S10e
`.dts` files are not published for the same reason.

## Publication note (ios-b1lte)

`mu/patches/platform.patch` does not contain the phone DTB (`Resources/DTBs/beyond1lte.dtb`) nor
the removal of `beyond1lte.dts`; `mu/patches/silicon.patch` does not contain the three BMP images
(HakiOS logo, licence to be checked). To rebuild the same FD you must supply your own DTB.
