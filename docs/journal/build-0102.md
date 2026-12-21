# Build 0102: accept the S10e 1080-pixel GOP for the XNU handoff

## Device result for boot-10

The S10e test unit (SM-G970F, `RR8M20M904Z`) was flashed from Download mode with
Heimdall and boot-10 came up: the six-item menu is drawn, **touch selection works and Bixby works as
the confirm key**. The earlier blockers (dead power key, no touch, no reboot path) are gone.

Choosing "Boot iOS" then stopped on the text console with:

```
Unsupported GOP framebuffer: Bad Buffer Size
```

That message is the `GetVideo` rejection in `XnuLoader.c`, not a touch or XNU problem.

## Why

`GetVideo` required at least 1184 x 864 pixels because the handoff progress panel was a fixed
1184-pixel-wide rectangle centred on a 1440-pixel screen. The S10e GOP is 1080 x 2280 with a matching
`PixelsPerScanLine` and `FrameBufferSize`, so the only failing condition was the width.

## Changes

- `XnuLoader/Progress.h`: `B2L_PROGRESS_WIDTH` 1184, new `B2L_PROGRESS_MIN_WIDTH` 720 (the label column
  needs 720 pixels) and `B2L_PROGRESS_MIN_HEIGHT` 864.
- `XnuLoader/Progress.c`: the panel uses `min(Width, 1184)` and is centred in the remaining space, so on
  the S10e it spans the full 1080 pixels. Height stays `Height/3` with six 96-pixel rows (576 pixels).
- `XnuLoader/XnuLoader.c`: `GetVideo` accepts 720 x 864 or larger.
- `tests/progress_test.c`: adds the 1080 x 2280 geometry, checks all six stage swatches and that pixels
  outside the panel are untouched, and keeps a 719-pixel-wide screen rejected.
- `docs/efi-xnu-loader.md`: documents the 720 x 864 minimum.

The physical framebuffer geometry still comes from GOP, and the kernel-side logical canvas stays
`b2l_fb_lw=880 b2l_fb_lh=1912` at scale 2.

## Verification

- `scripts/test-loader.sh` (host): all tests pass, including
  `Direct framebuffer progress bounds and stage tests passed` and `boot_menu_draw_test: ok`.
- CI run `50790047126` (run number 11, commit `dc239f9`): success, artifact `beyond0lte-boot-11`.
  - `boot.img` 27,133,000 bytes, SHA-256 `de250582c4e7aa19e263d3f06f2a8b0b3f73ac228ef89ef1be8e6a57689a263c`
  - `SILICIUM_UEFI.fd` 4,194,304 bytes, SHA-256 `be98917661531ccd4dd6cfa0772f7f4ef545350976136f8d98784456a50cd1fd`
  - `XnuLoader.efi` 534,528 bytes, SHA-256 `b164636d84700a902c914039df0621a3f39030a20a6439c5d3dc80a08eaf9ab4`
  - `mach.development.b2l` 22,571,784 bytes, SHA-256 `08d5cf30b7308c87be4c78be0b2e921eab15b2b5f4460809b66e8b1761e3747e`
  - `sha256sum -c SHA256SUMS` OK, `scripts/package-boot.py --verify` OK, `wifi_mac_present: false`.
  - `fv-list.py --grep B2L`: `B2LTouchDxe` 48,756 bytes and `B2LXnuEmbedded` 534,606 bytes.

## Next

Flash `out/beyond0lte-boot-11/boot.img` to BOOT only (TWRP guarded script or Heimdall `--BOOT`), choose
"Boot iOS" and check the six-stage handoff panel (MAP READY, EBS RETURN, HANDOFF, CACHE CLEAN, MMU OFF,
KERNEL JUMP). If XNU starts, the next output is the kernel early console; if it fails after the loader,
the failure is no longer the framebuffer size check.
