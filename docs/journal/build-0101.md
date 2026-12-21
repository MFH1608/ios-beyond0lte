# Build 0101: touchscreen diagnostics on the boot menu

## Why

Boot-8 (`ce7fe85`, artifact `beyond0lte-boot-8`) was the first build with touch selection and Bixby as
the confirm key, but the test S10e is still sitting in the boot-6 menu and could not be flashed. The
next hardware session therefore has to answer "why does touch not respond?" from the screen alone: this
firmware has no serial console, no USB host stack, no armed watchdog, and a failed boot returns to the
menu without a countdown.

A packaging doubt was settled first. A plain search of `SILICIUM_UEFI.fd` finds neither the GUID nor the
name of `B2LTouchDxe`, because `FVMAIN_COMPACT` is an LZMA guided section. Decompressing it with the new
`tools/host/fv-list.py` lists 58 FFS files, including `B2LTouchDxe` (48,756 bytes, DRIVER) and
`B2LXnuEmbedded` (533,070 bytes, APPLICATION) in boot-8. The driver was in the firmware all along, so a
failure can only come from the controller bring-up, not from the build.

## Changes

- `XnuLoader/BootMenuEfi.c`: when `B2LTouchDxe` is absent, reports another protocol revision, or its
  init, probe or transfers failed, the loader builds one or two dim lines above the key hints and
  redraws when that text changes (checked every 100 ms). First line: init/probe/last-poll status and the
  five device-ID bytes. Second line, only after a transfer failure: `FS1`, `FS2`, last `INT`/`ERROR`
  registers and the failure count. A healthy driver produces an empty string and leaves the menu
  untouched. The text-console fallback prints the same lines.
- `XnuLoader/BootMenuDraw.c/.h`: new `diag` field in `struct b2l_menu_view`, drawn with the 16x32
  Spleen font at most two lines high, positioned above the footer.
- `B2LTouchDxe.c`: a PMIC protocol failure no longer aborts the init. The DT marks `tsp_io` (LDO19) and
  `tsp_avdd` (LDO27) `regulator-boot-on`, so S-Boot normally leaves them on; both rails are still
  enabled, never power-cycled and never disabled, and each status stays in the diagnostic protocol.
- Menu hints name Bixby and touch as select keys, also in the console fallback.
- `docs/boot-menu.md`: key table and the diagnostic format; `docs/installation.md`: how to leave a stuck
  menu (no USB, no watchdog, dead power key → battery drain, then Vol Up + Bixby + USB for TWRP), and
  that a long power press is the keypad's Esc, which current loaders treat as confirm.
- `tools/host/fv-list.py`: lists the FFS files of an FD image, decompressing LZMA guided sections.

## Verification

- `scripts/test-loader.sh`: all host tests pass, including the extended `boot_menu_draw_test`, which
  renders the 1080 x 2280 layout with a two-line diagnostic and asserts that it changes pixels and stays
  inside the panel.
- CI run `50762310188` (run number 10, commit `37b617c`): success, artifact `beyond0lte-boot-10`.
  - `boot.img` 27,133,000 bytes, SHA-256 `757cf7b1688286c6c5f9ca47bf308a2a5e26ef4af3e07138f7f206978be306fb`
  - `SILICIUM_UEFI.fd` 4,194,304 bytes, SHA-256 `94ff28bb3aa9eddde9c20fbf7d13fd2b88508d930fea78d0ceafd6048c892c91`
  - `XnuLoader.efi` 534,528 bytes, SHA-256 `807f630ff559c54b2b472b21e372903a135be5213325c2d3374e9725030ac6a3`
  - `mach.development.b2l` 22,571,784 bytes, SHA-256 `b790aec01ac161806f6d06ccaa8cab67500a8352dc28d389fa70e41619d30b50`
  - `sha256sum -c SHA256SUMS` OK, `scripts/package-boot.py --verify` OK, `wifi_mac_present: false`.
  - `fv-list.py --grep B2L`: `B2LTouchDxe` 48,756 bytes and `B2LXnuEmbedded` 534,606 bytes.
  - `XnuLoader.efi` contains the new format strings (`touch: no driver`, `touch: init`, …), so the
    diagnostic code is really in the artifact.

## Next

Flash `out/beyond0lte-boot-10/boot.img` to BOOT (`sda14`) only, from TWRP:

```sh
IMAGES=boot IMAGES_DIR=out/beyond0lte-boot-10 tools/flash-kit/flash-images.sh
```

Then read the menu: no dim line and cards that respond to touch mean the driver is alive; a `touch:`
line gives the failing stage directly.
