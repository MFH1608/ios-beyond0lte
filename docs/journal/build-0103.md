# Build 0103: match the board DT compatible in the kernel config tables

## Device result for boot-11

Flashing boot-11 with Heimdall passed the previous loader failure. Choosing "Boot iOS" now shows the
XNU early console, followed by a panic:

```
Unable to find driver for this platform: "samsung,beyond0lte". @IOPPlatformExpert.cpp:2365
B2L PANIC FORMAT: Unable to find driver for this platform: "%s". @%s:%d
kernel panicked before debug and trace infrastructure initialized!
spinning forever...
```

The loader, GOP geometry and XNU entry are therefore working; XNU could not match its platform expert.

## Why

`kernel/patches/platform.patch` adds the B2L entries to `iokit/KernelConfigTables.cpp`, but both
`IONameMatch` strings were still the original S10+ literals:

- `B2LPlatformExpert` matched `samsung,beyond2lte`
- `AppleCLCD` matched `samsung,beyond2lte-display`

`XnuLoader` publishes the root and display compatibles from `B2L_BOARD_DT_COMPAT`, which is
`samsung,beyond0lte` on this board. Nothing matched the root platform device, so
`IOPPlatformExpert` panicked before any B2L driver could start.

## Changes

- `kernel/patches/platform.patch`: include `Kernel/arm/b2l_board_config.h` and build both
  `IONameMatch` values from `B2L_BOARD_DT_COMPAT` (plus `-display` for AppleCLCD). The generated
  `b2l_build_board.h` in the same directory still selects beyond0lte/beyond1lte/beyond2lte at build
  time, so the other two boards keep their own names.
- The platform patch hunk was checked with `git apply --check` against upstream XNU
  `ac9718fb1af6`.

## Verification

- CI run `50793753463` (run number 12, commit `523c7e7`): success, artifact `beyond0lte-boot-12`.
  - `boot.img` 27,133,000 bytes, SHA-256 `da186f77569bb178d6c23c38c4d3b06e9d88d78a8349f8e18eb5fbf7ce61107c`
  - `mach.development.b2l` 22,571,784 bytes, SHA-256 `7a97996fe24fe529201e44d1d255a7b982ac667b602750a98db4ed2f05bb555e`
  - `SILICIUM_UEFI.fd` 4,194,304 bytes, SHA-256 `be98917661531ccd4dd6cfa0772f7f4ef545350976136f8d98784456a50cd1fd` (unchanged from boot-11)
  - `XnuLoader.efi` 534,528 bytes, SHA-256 `b164636d84700a902c914039df0621a3f39030a20a6439c5d3dc80a08eaf9ab4` (unchanged from boot-11)
  - `sha256sum -c SHA256SUMS` OK, `scripts/package-boot.py --verify` OK, `wifi_mac_present: false`.
  - `strings mach.development.b2l` contains the embedded config table with
    `IONameMatch = 'samsung,beyond0lte'` and `IONameMatch = 'samsung,beyond0lte-display'`; no
    `samsung,beyond2lte` match entries remain in the binary.
  - `fv-list.py --grep B2L`: `B2LTouchDxe` 48,756 bytes and `B2LXnuEmbedded` 534,606 bytes.

## Next

Flash `out/beyond0lte-boot-12/boot.img` to BOOT only and choose "Boot iOS". The platform expert should
now log `B2L: starting device-tree platform expert` and continue into CPU, memory and UFS
initialization; any later panic line will name the next driver.
