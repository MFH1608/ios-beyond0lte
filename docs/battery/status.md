# Battery

**Status: ported from `KYordan/ios-s10e` branch `beyond0lte`; not boot-verified on this fork yet.**
The original S10e work (builds 30–33) publishes the real percentage, charging state,
temperature and design capacity to iOS through an `IOPMPowerSource`.

## How it works
- `drivers/battery/B2LBattery.h` is an `IOPMPowerSource` started by
  `platform/s10/kernel/B2LPlatformExpert.cpp` after the platform service is
  registered (it publishes itself after the first good fuel-gauge read). It is
  never on the boot path. Kill switches: `b2l_battery=0` (no driver),
  `b2l_chg_wdt=0` (never kick the charger watchdog) and `b2l_chg_ilim=0` (keep
  S-Boot's current limits).
- The MAX77705 fuel gauge (`0x36`) and charger (`0x69`) are accessed over the
  HSI2C controller at `0x15D60000` (USI_CMGP03 mode, gpm12/gpm13 pins, 100 kHz
  timings set up when the bootloader left the bus unconfigured). Poll interval
  is 10 s, first poll at 3 s.
- Registers: fuel gauge `RepCap 0x05`, `RepSOC 0x06`, `VCell 0x09`,
  `Current 0x0A`, `FullCapRep 0x10`; charger `CHG_INT_OK 0xB2`,
  `CHG_DETAILS_00 0xB3`, `CHG_DETAILS_01 0xB4`, `CHG_CNFG_06 0xBD`,
  `CNFG_02 0xB9`, `CNFG_09 0xC0`; USB-C BC status at `0x25:0x08`.
- `drivers/battery/B2LBatteryTemp.h` holds the S10e DTB thermistor ADC tables
  (battery channel 4, charger channel 3, USB channel 1) and the charge gate:
  battery stops at >= 45 C / resumes <= 42 C (and <= 5 C / >= 7 C), charger
  above 55 C / below 50 C, USB above 50 C / below 45 C. The charger thermistor
  lowers the input limit from 46 C until 44 C. ADC readings outside the table
  are treated as unknown and stop charging.
- Charging is enabled by kicking the charger watchdog (`CHG_CNFG_06` WDTCLR
  `01`, read-modify-write) only while a cable is present and the charge gate
  allows it. From a CDP/DCP source with battery 15–41 C the driver raises the
  limits to 1500 mA input / 1000 mA charge (1000 mA input when the charger is
  hot), writing `CNFG_09`/`CNFG_02`, reading them back, and restoring S-Boot's
  values if readback fails.
- Published properties: percentage (`RepSOC` rounded), voltage, current,
  external power, charging, fully charged, raw capacities, `Temperature` in
  0.01 C, and design capacity from `B2L_BATTERY_MAH` (3100 mAh for SM-G970F;
  3400 mAh / 4100 mAh for `beyond1lte` / `beyond2lte`).

## Local integration
- The old GPIO bit-banged battery driver (B1L-0354) and its
  `tests/test-battery-i2c.py` were replaced by the HSI2C driver. The vibrator
  (`drivers/haptic/B2LHaptic.h`) now shares the MAX77705 bus through
  `b2l_batt_reg_read`/`b2l_batt_reg_write` with a per-transaction `IOLock`.
  The read-only USB probe (`drivers/usb/B2LUsb.h`) has its own MMIO helper and
  is started from the battery driver's peripheral thread alongside the vibrator.
- `B2LCPU.cpp` no longer starts the old battery probe; the platform expert
  allocates and starts `B2LBattery`.

## Tests
- `tests/test_battery_temp.py`: host ASan/UBSan check of the thermistor tables,
  unknown readings, hysteresis charge gate, charger-hot input lowering and
  Samsung `CNFG_02`/`CNFG_09` encodings.
- `tests/test_battery_wiring.py`: static checks for the platform-expert start
  path, boot args, board capacities and haptic/USB integration.
