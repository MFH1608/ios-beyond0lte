# Build 0117: S6E3FA7 DCS reads still return one byte on boot-5; DSIM header serialization fix

## Boot-23 flash and boot-5 result

Boot-23 (`68e4ff5`, CI run `51091895838` attempt 2, artifact `beyond0lte-boot-23`)
was verified offline: decrypted `boot.img` 27,133,136 bytes, SHA-256
`87fe49d5bee4891a5f625b8ffceb24d8d4cfa6500abaa19052abf5e06ea152`, inner/outer
`SHA256SUMS` matched, `package-boot.py --verify` OK.

With explicit approval, BOOT only (`sda14`) was flashed with
`B2L_SERIAL=RR8M20M904Z tools/host/flash-boot.sh`; guards passed (root, SM-G970F,
BOOT block, 57,671,680 bytes, unmounted) and full-partition readback SHA-256 matched
(`BOOT-OK`). Backup baseline `boot.img` SHA-256 matched the phone backup hash.

The user booted iOS and reported the brightness slider still had no effect. The phone
returned to recovery; the persistent log was pulled read-only with
`scripts/pull-b2l-log.py` to `out/logs/ios26-23G90-boot5.log` (epoch 12, 1,778 records,
5,923,878 text bytes, region SHA-256 `383e918e…38a2`).

Boot-5 panel lines:

- `B2L PANEL: DSIM link0 00000000 link1 060007f4 link3 00000000 config 04807cff
  intsrc 01000000 intmsk 8e7b4447 fifo 00009507`
- `B2L PANEL: DSIM mipi status 20000000 dphy status 0007fc00`
- `B2L PANEL: read 04 asked 3 got 1 first 12000021`
- `B2L PANEL: read b1 asked 2 got 1 first 12000021`
- `B2L PANEL: power mode (1) 9e, id (1) 00 00 00`
- `B2L PANEL: start AOR (1) 0000`
- `B2L PANEL: slider not linked (start value unknown)`

The level-3 key write produced no observable change: boot-4 (no key3) and boot-5 (with
key3) both return the same 1-byte `00` for ID and AOR, while the 1-byte power-mode read
still returns `0x9e`. The expected unlocked S6E3FA7 ID first byte is `0x81` (all three
beyond0 panel tables have `.id = 0x810000`).

## Diagnosis: DSIM header wait race

LineageOS `dsim_write_data` clears `INTSRC` bit 28 (`SFR_PH_FIFO_EMPTY`) before every
header and waits for its completion (or checks the header FIFO on timeout). B2L instead
waited only on `FIFOCTRL` bit 10 (`EMPTY_PH_SFR`) after writing `PKTHDR`. That bit can
still read 1 in the cycle just after the write, so the `0x37` max-return-size packet and
the `0x06` DCS read — and the key long writes — could proceed without real serialization.
This fits both symptoms: a 1-byte read (power mode) works regardless of the stale max
return size, while multi-byte reads fall back to the 1-byte short response.

Verified against the LineageOS source: DSIM command encoding, payload packing, `0x37`
argument, BTA bit, and the level-1/2/3 key sequences all match on paper. `INTMSK`
`8e7b4447` leaves bit 28 (`SFR_PH_FIFO_EMPTY`) and bit 18 (`RX_DATA_DONE`) unmasked.

## Offline fix in `drivers/display/B2LPanel.h`

- `b2l_dsi_header` now clears `INTSRC` bit 28 before writing `PKTHDR` and waits for bit
  28 to set (50 ms bound) instead of trusting `FIFOCTRL` bit 10.
- After a long write (`0x39`) header it also waits for the payload FIFO empty bit
  (`FIFOCTRL` bit 8) so the next command cannot overwrite an undrained payload.
- Added start-of-thread diagnostics for `SFR_CTRL` (0x64), `ESCMODE` (0x2c),
  `CMD_CONFIG` (0x80), `TIMEOUT` (0x28), and `CLK_CTRL` (0x20); a `key3` line with
  `FIFOCTRL`/`INTSRC`; and `FIFOCTRL`/`INTSRC` on read shortfalls.
- Host test (`tests/test-panel-dcs.cpp`) now models `INTSRC` write-1-to-clear and
  `SFR_PH_FIFO_EMPTY`; new assertions reject a header when bit 28 never fires despite a
  stale `FIFOCTRL` empty bit, and reject an undrained long-write payload.
- Closed command list is unchanged (only exact level-1/2/3 keys, AOR within the normal
  table, and gamma update `F7 03`; no 0x51/HBM/MTP/flash).

Local checks passed: `tests/test_brightness_port.py`, `tests/test_board_profiles.py`,
`tests/test_s10e_diag.py`, the ASan/UBSan `test-panel-dcs` binary, and
`tests/test-boot-args.py` after refreshing the generated line numbers.

## Status

The fix is offline-tested only; no new BOOT has been flashed. The next step is a CI
artifact, offline verification, explicit approval for a guarded BOOT flash, and a boot-6
log pull to see whether ID reads `81 00 00`, AOR reads `00 0C`, and the slider links.
