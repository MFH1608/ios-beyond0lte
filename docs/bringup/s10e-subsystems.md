# S10e bring-up: vibrator, headphone jack, SIM/modem, sensors

Branch `b2l-s10e-bringup` adds safe, incremental support code for the Galaxy S10e
(`beyond0lte`, SM-G970F). Stage 1 (vibrator fix and the read-only Madera,
sensorhub and modem audits) has been built and booted on an SM-G970F; the log
`out/logs/s10e-boot-20261226-113526.txt` shows the expected probe results below.
Stage 2 first run (`out/logs/s10e-boot-20261226-141024.txt`) passed rails,
LDO18 enable/restore, reset and register restore, but returned `ffff` with auto
chip select. The board's `controller-data` specifies manual chip select and
feedback delay 1; the fix was booted again
(`out/logs/s10e-boot-20261226-160553.txt`) and now reads
`stage2 id=6371 (read, expect 6371) status=02040002 rev=0001`,
with `stage2 ldo18 restore=0 ... now=28 mode=0` and `stage2 restored ...`
matching the stage-1 audit. Stage 3 adds a SPI write-path check and the DT
access-detect/jack register setup with raw status sampling, then restores all
registers; it has not been booted yet.

All hardware facts come from the LineageOS `android_kernel_samsung_exynos9820`
sources (GPL-2.0) as reference only. The code here is original BSD-2-Clause
overlay code; no GPL source is copied.

The three audit probes read CMU_TOP gates first and only touch a peripheral's
pins or controller registers when that block's bus clock is reported open; when
a gate is closed they log the state and skip that part instead of risking a
stalled SFR access. They never write clocks, pins, resets or buses in the
default (`=1`) mode. Only `b2l_madera=2`/`3` and the existing vibrator start-up
write hardware, and all restore or bound what they touch.

## Boot arguments

| Argument | Default | Effect |
|---|---|---|
| `b2l_haptic` | `1` | `0` disables the MAX77705 vibrator start-up. |
| `b2l_haptic_test` | `1` | Existing vibrator self-test gate. |
| `b2l_madera` | `1` | `0` off; `1` read-only CS47L93/SPI2 audit; `2` audit plus gated silicon-ID/revision read; `3` adds a SPI write-path check and DT access-detect/jack register setup plus raw status sample (writes clocks/pins/SPI/codec registers only inside the probe, then restores them). |
| `b2l_sensor` | `1` | `0` off; `1` read-only BCM4773/SPI17 audit. |
| `b2l_modem` | `1` | `0` off; `1` read-only S5000AP clock/pin/DT/DIT audit. |

The `b2l_madera=2` test argument is not hardcoded in the loader. It is opt-in
per build through the `Build boot.img (XNU + UEFI)` workflow input
`extra_boot_args` (e.g. `b2l_madera=2`), which `scripts/build-efi.sh` validates
and appends as `B2L_EXTRA_BOOT_ARGS` to `XnuLoader`'s command line. Leave it
empty for normal builds.

## What is implemented now

### Vibrator

- `b2l_board_config.h` defines `B2L_HAPTIC_PERIOD_NS`: `37741u` for beyond0lte
  (DT `haptic,period=37741`, linear 0832RC) and the previous `48828u` fallback
  for beyond1lte/beyond2lte.
- `B2LHaptic.h` keeps the existing PWM measurement and run-time limits, but:
  - derives the MAX77705 `MCONFIG` off value from what is actually in the
    register instead of requiring exactly `0x82`;
  - enables `MAINCTRL1.BIASEN` only if S-Boot left it off, with readback;
  - enforces `MOTOR_LRA` and `DIVIDER_128` with `MOTOR_EN` clear, then reads
    back before accepting the vibrator.

Stage-1 boot log confirms the register path:
`main1 81 mconfig 82 -> 82 (off 82, period 37741 ns)`,
`timer 1000594 Hz ... -> 37 counts per 37741 ns period`, `boot pulse 300 ms`,
`motor on` and `motor off` with no rejection lines. Whether the motor actually
moved during the 300 ms pulse still needs a physical check (and a test tone via
`/dev/hakios-haptic`). This is the only part that writes device state by default
at boot.

### Headphone jack / Madera CS47L93

- New `drivers/audio/B2LMadera.h`, called once from `B2LCPU.cpp` after
  `b2l_audio_probe()`.
- Stage 1 (`b2l_madera=1`, default) is read-only: logs SPI2/USI01/CMU_PERIC0
  clocks and QCH, USI mode register, SPI2 registers, and the SPI2/reset/IRQ pin
  states (`gpp0-4/5/6/7`, `gpg1-0`, `gpa2-2`).
- Stage 1 boot log confirms the expected pre-driver state: `spi2_regs=1`,
  `peric0_pins=1`, `gpp0_fn=0000` (pins still function 0), `reset=fn1/0`,
  `irq=fn0/1`, `usi_mode=00000000 (spi=0)`, `usi_reset=1`, clocks and QCH open,
  and SPI2 registers readable.
- Stage 2 first run (2026-12-26 14:10 log): `ldo17=ec mode=3 vsel=2c (1800 mV)`,
  `ldo18=28 mode=0`, LDO18 enable readback `now=e8 mode=3`, `id=ffff` / `rev=ffff`
  with `status=02040002` (8 bytes shifted, MISO idle high), LDO18 restored to
  `28 mode=0` and all SFR/pin values matched stage 1. Cause: the DT has
  `samsung,spi-chip-select-mode = <0>` (manual CS) and
  `samsung,spi-feedback-delay = <1>`, so the frame must use `SLAVE_SEL=0` while
  selected, `SLAVE_SEL=1` after, and `FB_CLK=1` (both fixed in `B2LMadera.h`).
- Stage 2 (`b2l_madera=2`) performs the CS47L93 register `0x00` (silicon ID,
  expected `0x6371`) and `0x01` (revision) reads over SPI2 in mode 0. Before
  touching SPI2 it checks the codec rails through ACPM MFD (S2MPS19, speedy type
  `0x01`, channel 2): LDO17 `vdd_pmic_codec_1p8` (`0x56`, always-on/boot-on)
  must be enabled, and LDO18 `vdd_codec_1p2` (`0x57`, DCVDD/CPVDD2, not
  always-on in DT) is switched to ON mode only if it is not already on. It
  asserts reset `gpg1-0` low as an output while the rail ramps, releases it
  high, then runs the two reads. It saves and restores every touched LDO18 mode,
  clock gate, QCH, divider, pin, USI mode and SPI register, and asserts reset
  low again before disabling LDO18.
- Stage 3 (`b2l_madera=3`) first proves the SPI write path by toggling bit 0 of
  `SAMPLE_RATE_1` (`0x0102`), reading it back and restoring it. It then applies
  the beyond0lte DT access-detect fields with readback: `GP_SWITCH_1` (`gpsw
  <3 0>`), `MIC_DETECT_1_CONTROL_1` (bias start 1, rate 7, bias source 4,
  dbtime 1, `MICD_ENA` left off), `MIC_DETECT_1_CONTROL_0` (sense 0, ground 1),
  `HEADPHONE_DETECT_0` (ground 1), `OUTPUT_PATH_CONFIG_2` (HP ground 1),
  `INTERRUPT_DEBOUNCE_7` (JD1/JD2/clamp debounce), `MICD_CLAMP_CONTROL` (mode
  `0x8`, JD1L_JD2L) and `JACK_DETECT_ANALOGUE` (JD1+JD2). After the 30 ms init
  plus 300 ms debounce it logs `IRQ1_RAW_STATUS_7` (`raw`, JD1/JD2/clamp
  rise/fall bits, `present` from `MICD_CLAMP_RISE_STS1`) and the raw
  `MIC_DETECT_1_CONTROL_3/4` values, then restores every codec register and
  verifies the readback before the usual reset/SFR/LDO restore.
- Not implemented yet: headphone routing in the audio HAL, codec firmware/DSP,
  and actual audio playback. Those are later stages after stage 3 logs confirm
  the write path and jack status.

### Sensors / BCM4773

- New `drivers/sensor/B2LSensor.h`, called once from `B2LCPU.cpp`.
- Read-only audit (`b2l_sensor=1`): CMU_TOP PERIC1 gates, CMU_PERIC1 GPIO/USI16
  clocks, QCH, mux/divider, USI16 mode register (`0x10821048`), SPI17 registers
  when already clocked, sensorhub sideband pins (`gph0-0/1/2/3`, `gpa0-5`,
  `gpa1-7`, `gpa4-0`, `gpg0-2`, `gpg4-1/2`) and XNU DT nodes
  `/amba/spi@10970000` and `/amba/spi@10970000/BCM4773@0` (`xnu_dt_*` fields).
- Stage-1 boot log confirms `spi17_regs=1`, clocks open, pins all function 0 and
  `usi_reset=1`. XNU sees only the synthetic device tree built by
  `boot/xnuloader/XnuLoader/DeviceTree.c`, which has no SPI17/BCM4773 nodes, so
  `xnu_dt_parent=0/0 xnu_dt_child=0 xnu_dt_compat=0/0 xnu_dt_max_hz=0` are
  expected synthetic-tree diagnostics, not hardware failures.
- No pin, clock, rail, firmware or SPI transfer is written.
- Not implemented yet: `vdd_mcu_1p8` power control, host-request/boot handshake,
  BCM4773 firmware download, SSP transport, and sensor registration.

### SIM / modem S5000AP

- New `drivers/modem/B2LModem.h`, called once from `B2LCPU.cpp`.
- Read-only audit (`b2l_modem=1`): CMU_TOP APM/BUSC bus gates; CMU_BUSC DIT and
  SYSREG_BUSC clocks/QCH; CMU_APM mailbox clocks/QCH; DIT status
  (`INT_PENDING`, `STATUS`, `BUS_ERROR`) and SYSREG_BUSC `0x1700/0x1704` only if
  those clocks are already open; CP/AP revision strap pins (`gpg3-4..1`,
  `gpg1-5..2`); XNU DT nodes `/mif_pdata`, `/mailbox_cp`, `/shmem`,
  reserved-memory `modem_if`/`cp_ram_logging`/`modem_spare` (`xnu_dt_*`); and
  the `mif_pdata` identity fields when present.
- Stage-1 boot log confirms `busc_regs=1 apm_regs=1 dit_clk=1 sysreg_clk=1
  pins=1 cp_fn=0332 cp_dat=0e ap_fn=0000 ap_dat=05`, with DIT/SYSREG idle.
  Because XNU sees only the synthetic device tree, `xnu_dt mif=0/0/0 ... mbx=0/0
  shm=0/0 rmem=000` is expected and is not counted as a failure.
- No CP power, reset, firmware load, mailbox write, shared-memory access or SIPC
  channel is touched.
- Not implemented yet: CP power/reset sequencing, modem firmware loading via
  boot/Shmem/BootLink, SIPC 5.0 control/data channels, SIM/HLOS interface, and
  RIL-facing userspace.

## Hardware test plan

Build the kernel with the branch, boot with the default arguments, and collect
the persistent log (`dmesg`/`B2L` diag log). Use `b2l_* =0` to disable any probe
that causes trouble.

### 1. Vibrator

1. Boot with defaults and check:
   - `B2L HAPTIC: main1 ... mconfig ... (off ..., period 37741 ns)`
   - `B2L HAPTIC: ... timer ... counts per 37741 ns period`
   - no `no vibrator` / `not LRA/div128` / `timer too fast` lines.
2. Trigger `/dev/hakios-haptic` with a short test tone (or existing actuator
   test). Pass: motor spins with a smooth, non-buzzing feel; stop returns
   `MCONFIG` to the derived off value.
3. If the motor still does not move, attach the full `B2L HAPTIC` lines and the
   MAX77705 `MAINCTRL1`/`MCONFIG` start values.

### 2. Madera / headphone jack

1. Boot with `b2l_madera=1`; capture all `B2L MADERA` lines:
   - `cmu_top peric0_bus=... peric0_ip=...`
   - `cmu_peric0 gpio_pclk=... gpio_qch=... usi01 ipclk=... pclk=... qch=... mux=... div=...`
   - `spi2 ch=... mode=... ... mode_reg=...`
   - `verdict spi2_regs=... peric0_pins=... pins gpp0_fn=... reset=fn... irq=fn... usi_mode=...`
2. Build/boot once with the opt-in extra boot arg `b2l_madera=2` (workflow
   input `extra_boot_args`) and capture:
   - `stage2 clocks=... div=... mux=...`
   - `stage2 rails e17=... ldo17=... mode=... vsel=... e18=... ldo18=...`
   - `stage2 ldo18 enable=... read=... now=...` (only if LDO18 was off)
   - `stage2 id=... rev=...` (expect ID `6371`; rev low 8 bits)
   - `stage2 ldo18 restore=... now=...` and `stage2 restored ...`; verify the
     restored values match the stage-1 audit values and that LDO18 is back to
     its original mode.
3. Pass for stage 2: LDO17 enabled, LDO18 enable/restore confirmed, `id=6371`,
   SPI bus lines show activity during the two reads, and all restored registers
   match the pre-probe dump. Stage 2 has passed on hardware with `id=6371`,
   `rev=0001` and `ldo18 restore ... now=28 mode=0`.
4. Build/boot with `b2l_madera=3` and capture:
   - `stage3 write reg=0102 orig=... probe=... read=... restore=... ok=1`
   - eight `stage3 accdet reg=... ... ok=1` lines
   - `stage3 jack raw_ok=1 raw=... present=... jd1 r/f=... jd2 r/f=... clamp r/f=...`
   - `stage3 micd ctrl3_ok=... ctrl4_ok=... all_ok=1`
   - `stage3 restored accdet entries=8 ok=1` plus the usual stage-2 restore.
   Pass: write path `ok=1`, all eight access-detect writes read back, and
   `stage3 restored ... ok=1`. Compare `raw` with the jack unplugged and
   plugged (both states should be recorded; `present` follows
   `MICD_CLAMP_RISE_STS1` because DT sets `cirrus,jd-use-jd2`).
5. Audio routing/playback remain expected failures until a later stage; they
   are not claimed by this branch.

### 3. BCM4773 sensorhub

1. Boot with `b2l_sensor=1` and capture all `B2L SENSOR` lines:
   - Stage-1 log: `verdict spi17_regs=1 peric0_pins=1 peric1_pins=1 pins
     gph0_fn=0000 ... usi_mode=00000000 (spi=0) usi_reset=1
     xnu_dt_parent=0/0 xnu_dt_child=0 xnu_dt_compat=0/0 xnu_dt_max_hz=0`
   - `spi17 ch=... mode=... usi_con=... mode_reg=...`
2. Pass for this stage: SPI17 registers readable with clocks open and pins
   still unconfigured (expected before driver init). The `xnu_dt_*` zeros are
   expected because XNU only sees the synthetic tree; the real DTB facts live
   in the audit header comments. No sensor functionality is expected yet.

### 4. S5000AP modem

1. Boot with `b2l_modem=1` and capture all `B2L MODEM` lines:
   - `cmu_top peric0_bus=... apm_bus=... busc_bus=...`
   - `cmu_busc ...` and `cmu_apm mailbox ...`
   - Stage-1 log: `xnu_dt mif=0/0/0 name=0 type=0 ipc=0 links=0 net=0
     handover=0 mbx=0/0 shm=0/0 rmem=000`
   - Stage-1 log: `verdict busc_regs=1 apm_regs=1 dit_clk=1 sysreg_clk=1 pins=1
     cp_fn=0332 cp_dat=0e ap_fn=0000 ap_dat=05`
2. Pass for this stage: clocks/mailbox gates open, DIT/SYSREG readable and idle,
   and the CP/AP straps are visible. The `xnu_dt_*` zeros are expected because
   XNU only sees the synthetic tree, not Samsung's appended DTB. No modem or SIM
   function is expected yet.

## Next stages (blocked on hardware logs)

1. **Madera stage 3 validation, then stage 4**: boot with `b2l_madera=3` and
   check the write path, access-detect readback, raw jack status with the jack
   unplugged/plugged and full restore; then add headphone output routing and
   the audio-HAL feed.
2. **Sensorhub stage 2**: power `vdd_mcu_1p8`/rails, release host request, add
   SPI17 transfer + BCM4773 boot/firmware/SSP transport.
3. **Modem stage 2**: CP power/reset, firmware image loading, shared-memory and
   mailbox bring-up, SIPC 5.0 control/data transport, SIM/HLOS interface.
