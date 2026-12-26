# S10e bring-up: vibrator, headphone jack, SIM/modem, sensors

Branch `b2l-s10e-bringup` adds safe, incremental support code for the Galaxy S10e
(`beyond0lte`, SM-G970F). Nothing in this branch has been built or tested on a
phone yet; the probes are deliberately read-only until the logs below are
collected.

All hardware facts come from the LineageOS `android_kernel_samsung_exynos9820`
sources (GPL-2.0) as reference only. The code here is original BSD-2-Clause
overlay code; no GPL source is copied.

The three audit probes read CMU_TOP gates first and only touch a peripheral's
pins or controller registers when that block's bus clock is reported open; when
a gate is closed they log the state and skip that part instead of risking a
stalled SFR access. They never write clocks, pins, resets or buses in the
default (`=1`) mode. Only `b2l_madera=2` and the existing vibrator start-up write
hardware, and both restore or bound what they touch.

## Boot arguments

| Argument | Default | Effect |
|---|---|---|
| `b2l_haptic` | `1` | `0` disables the MAX77705 vibrator start-up. |
| `b2l_haptic_test` | `1` | Existing vibrator self-test gate. |
| `b2l_madera` | `1` | `0` off; `1` read-only CS47L93/SPI2 audit; `2` audit plus gated silicon-ID/revision read (writes clocks/pins/SPI only inside the probe, then restores them). |
| `b2l_sensor` | `1` | `0` off; `1` read-only BCM4773/SPI17 audit. |
| `b2l_modem` | `1` | `0` off; `1` read-only S5000AP clock/pin/DT/DIT audit. |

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

Hardware validation is still required (this is the only part that writes device
state at boot).

### Headphone jack / Madera CS47L93

- New `drivers/audio/B2LMadera.h`, called once from `B2LCPU.cpp` after
  `b2l_audio_probe()`.
- Stage 1 (`b2l_madera=1`, default) is read-only: logs SPI2/USI01/CMU_PERIC0
  clocks and QCH, USI mode register, SPI2 registers, and the SPI2/reset/IRQ pin
  states (`gpp0-4/5/6/7`, `gpg1-0`, `gpa2-2`).
- Stage 2 (`b2l_madera=2`) performs the CS47L93 register `0x00` (silicon ID,
  expected `0x6371`) and `0x01` (revision) reads over SPI2 in mode 0. It saves
  and restores every touched clock gate, QCH, divider, pin, USI mode and SPI
  register, and drives reset `gpg1-0` high only during the probe.
- Not implemented yet: codec power supplies/LDO sequencing, access-detect jack
  and headset-mic configuration, headphone routing in the audio HAL, and codec
  firmware. Those are later stages after stage 2 logs confirm the SPI path and
  chip identity.

### Sensors / BCM4773

- New `drivers/sensor/B2LSensor.h`, called once from `B2LCPU.cpp`.
- Read-only audit (`b2l_sensor=1`): CMU_TOP PERIC1 gates, CMU_PERIC1 GPIO/USI16
  clocks, QCH, mux/divider, USI16 mode register (`0x10821048`), SPI17 registers
  when already clocked, sensorhub sideband pins (`gph0-0/1/2/3`, `gpa0-5`,
  `gpa1-7`, `gpa4-0`, `gpg0-2`, `gpg4-1/2`) and DT nodes
  `/amba/spi@10970000` and `/amba/spi@10970000/BCM4773@0`.
- No pin, clock, rail, firmware or SPI transfer is written.
- Not implemented yet: `vdd_mcu_1p8` power control, host-request/boot handshake,
  BCM4773 firmware download, SSP transport, and sensor registration.

### SIM / modem S5000AP

- New `drivers/modem/B2LModem.h`, called once from `B2LCPU.cpp`.
- Read-only audit (`b2l_modem=1`): CMU_TOP APM/BUSC bus gates; CMU_BUSC DIT and
  SYSREG_BUSC clocks/QCH; CMU_APM mailbox clocks/QCH; DIT status
  (`INT_PENDING`, `STATUS`, `BUS_ERROR`) and SYSREG_BUSC `0x1700/0x1704` only if
  those clocks are already open; CP/AP revision strap pins (`gpg3-4..1`,
  `gpg1-5..2`); DT nodes `/mif_pdata`, `/mailbox_cp`, `/shmem`, reserved-memory
  `modem_if`/`cp_ram_logging`/`modem_spare`; and the `mif_pdata` identity fields.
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
2. If the SPI2/USI01 clocks are open or can be opened safely, boot once more
   with `b2l_madera=2` and capture:
   - `stage2 clocks=... div=... mux=...`
   - `stage2 id=... rev=...` (expect ID `6371`; rev low 8 bits)
   - `stage2 restored ...` and verify the restored values match the stage-1
     audit values.
3. Pass for stage 2: `id=6371`, SPI bus lines show activity during the two
   reads, and all restored registers match the pre-probe dump.
4. Jack detection/audio routing remain expected failures until the next stage;
   they are not claimed by this branch.

### 3. BCM4773 sensorhub

1. Boot with `b2l_sensor=1` and capture all `B2L SENSOR` lines, especially:
   - `verdict spi17_regs=... peric0_pins=... peric1_pins=... pins gph0_fn=2222 ... hostreq_fn=15 ... usi_mode=... (spi=1) dt_parent=1/1 dt_child=1 compat=1/1 max_hz=25000000`
   - `spi17 ch=... mode=... usi_con=... mode_reg=...`
2. Pass for this stage: DT child present with `compat=1`, max frequency
   25 MHz, all expected pin functions match, and clocks/pins are visible in the
   audit. No sensor functionality is expected yet.

### 4. S5000AP modem

1. Boot with `b2l_modem=1` and capture all `B2L MODEM` lines:
   - `cmu_top peric0_bus=... apm_bus=... busc_bus=...`
   - `cmu_busc ...` and `cmu_apm mailbox ...`
   - `dt mif=1/1/1 name=1 type=11 ipc=50 links=200 net=0 handover=0 mbx=1/1 shm=1/1 rmem=111`
   - `verdict busc_regs=... apm_regs=... dit_clk=... sysreg_clk=... pins=1 cp_fn=...`
2. Pass for this stage: DT identity fields match S5000AP/SIPC 5.0, straps are
   visible, and the clock/mailbox state is logged. No modem or SIM function is
   expected yet.

## Next stages (blocked on hardware logs)

1. **Madera stage 3**: enable the codec supplies/reset sequence, then configure
   access-detect/headset-mic and route headphone output through the existing
   audio path.
2. **Sensorhub stage 2**: power `vdd_mcu_1p8`/rails, release host request, add
   SPI17 transfer + BCM4773 boot/firmware/SSP transport.
3. **Modem stage 2**: CP power/reset, firmware image loading, shared-memory and
   mailbox bring-up, SIPC 5.0 control/data transport, SIM/HLOS interface.
