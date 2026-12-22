# Display brightness: status

**Works on the B1L baseline (owner-checked on B1L-0373); S10e (`beyond0lte`) support is ported but not yet working on the phone.** On boot-4 and boot-5 the S10e panel thread reads power mode `0x9e`, but ID and AOR multi-byte reads return only one byte `00` — even after boot-23 added the level-3 key unlock; it therefore logs `slider not linked` and keeps the bootloader brightness. The next build serializes each DSIM header on `INTSRC` bit 28 (`SFR_PH_FIFO_EMPTY`) and adds register diagnostics; it is not yet flashed. See [build 0115](../journal/build-0115.md) and [build 0117](../journal/build-0117.md).

## How it works
1. **iOS side.** `AppleARMBacklight`, attached under `AppleCLCD` (`B2LFramebuffer.cpp`), carries `backlight-control` and publishes three things CoreBrightness and BrightnessControl read:
   - `IODisplayParameters` (`brightness`, `BrightnessMilliNits` 1..1060 nits, `BrightnessMicroAmps`);
   - the d94ap `backlight-marketing-table`;
   - `backlight-calibration-parameters`.

   Without the table and the calibration, backboardd crashes in CoreBrightness (B1L-0361..0369). Putting `backlight-control` on `AppleCLCD` itself makes iOS crawl (B1L-0363..0364).
2. **Requests.** `setProperties` receives `brightness-nits` (16.16 nits at every level; plain nits <= 2000 are still accepted for hand tests and older NVRAM values) and `DisplayBrightnessNitsNVRAM`, and only records them through `b2l_panel_request`. It never touches the panel. The NVRAM value is used until the first live request.
3. **Crash guard** (ported from S10e builds 26/34). A `backboardd` exception in its first 60 s while the service is published calls `b2l_backlight_client_crashed()` from `bsd/kern/kern_exit.c` (`kernel/patches/ipc-diag.patch`), which removes the service so the next `backboardd` starts without it instead of reboot-looping; later crashes leave brightness alone.
4. **Panel thread** (`drivers/display/B2LPanel.h`). It sends DCS commands through DSIM0 (0x19080000), left in command mode by S-Boot:
   - one path, under `b2l_dsi_lock`, outside the swap path, every wait bounded (50 ms per packet, 100 ms per read);
   - closed list of commands: level-1/2/3 key enable/disable (`9F`, `F0`, `FC`), AOR (`B1`, only within the board's normal table) and gamma update (`F7 03`);
   - S6E3FA7 ID (`0x04`) and AOR (`0xB1`) reads use the level-3 key; AOR writes use level 2, then read back under level 3; every path closes the keys;
   - each DSIM header waits for `INTSRC` bit 28 (`SFR_PH_FIFO_EMPTY`) and long writes also wait for the payload FIFO; each AOR write is read back, and the first anomaly turns the path off;
   - the bootloader's AOR is read first; if it cannot be read, nothing is written.
5. **Mapping.** 1..1060 nits are mapped on a log scale over the board's normal AOR range. Each step covers a quarter of the remaining distance, every 16 ms. There is no HBM, no `0x51` and no MTP/flash write.

Panel profiles in `platform/s10/kernel/b2l_board_config.h`:
- `beyond0lte` (SM-G970F, S6E3FA7): 1080x2280, vtotal 2304, AOR `0x0014..0x08D4` (medium `0x04B2`), 64-point AOR table in `B2LPanel.h`.
- `beyond1lte` / `beyond2lte` (S6E3HA9): vtotal 3064, AOR `0x0014..0x0BC9` (medium `0x0601`).

Panel facts are from LineageOS `android_kernel_samsung_exynos9820` (dpu20/cal_9820, panel/s6e3fa7 and panel/s6e3ha9): facts only, no code copied.

## Measured (B1L-0372)
- Panel ID `a1 00 13`, power mode `0x9F`.
- AOR left by S-Boot: `0x0440`.
- DSIM CONFIG `0x04887cff` (command mode, DSC on).
- On the 9820, `LINK_STATUS3` reads 0 even with the panel lit; the PLL lock is in the PHY. That false check stopped B1L-0371.

## Measured on S10e (boot-4 and boot-5)
- DSIM CONFIG `04807cff` (command mode, DSC off as expected for s6e3fa7), FIFOs empty
  (`00001507` boot-4, `00009507` boot-5).
- Boot-4 (no key3) and boot-5 (boot-23, with level-3 key) behave identically:
  power mode read: 1 byte `0x9e`; ID `0x04` (asked 3): 1 byte `00 00 00` (`first 12000021`);
  AOR `0xB1` (asked 2): 1 byte `00 00` (`first 12000021`); `slider not linked` for now.
- The expected unlocked S6E3FA7 ID starts with `0x81` (lineage tables `.id = 0x810000`), so the
  1-byte `00` answer is still unresolved.
- Boot-5 DSIM state: `link0 00000000 link1 060007f4 link3 00000000 config 04807cff
  intsrc 01000000 intmsk 8e7b4447 fifo 00009507`; `mipi status 20000000 dphy status 0007fc00`.
  `INTSRC` bit 28 (`SFR_PH_FIFO_EMPTY`) and bit 18 (`RX_DATA_DONE`) are unmasked in `INTMSK`.

## Boot-23 follow-up (offline, not yet flashed)
- Wait on `INTSRC` bit 28 after every `PKTHDR` write instead of polling the possibly stale
  `FIFOCTRL` bit 10, and wait for the payload FIFO to drain after long writes; this mirrors
  LineageOS `dsim_write_data` and serializes `0x37` (max return size) before `0x06` (DCS read).
- Log `SFR_CTRL` (0x64), `ESCMODE` (0x2c), `CMD_CONFIG` (0x80), `TIMEOUT` (0x28),
  `CLK_CTRL` (0x20), and `FIFOCTRL`/`INTSRC` after key3 and on read shortfalls.

## Not done
- **Absolute luminance.** The bootloader's gamma is kept, so the nits iOS asks for are not calibrated. The S10e AOR table is derived from Samsung's normal range; on-device brightness tuning may adjust the endpoints.
- **Auto-brightness** (no ambient light sensor driver).

Boot-args: `b2l_backlight=0` (no service), `b2l_panel=0` (no DCS), `b2l_panel_test=1` (B1L-0371's 3 s test), `b2l_panel_delay=N` (seconds before the panel thread starts).
Host test: `tests/test-panel-dcs.cpp` (run by `tests/test_brightness_port.py`).
