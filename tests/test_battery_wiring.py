#!/usr/bin/env python3
"""Static checks for the S10e MAX77705 battery port and its local haptic/USB wiring."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

class BatteryWiringTests(unittest.TestCase):
    def read(self, rel):
        return (ROOT / rel).read_text()

    def test_battery_is_started_by_platform_expert_with_kill_switch(self):
        pe = self.read('platform/s10/kernel/B2LPlatformExpert.cpp')
        self.assertIn('#include "B2LBattery.h"', pe)
        self.assertIn('PE_parse_boot_argn("b2l_battery"', pe)
        self.assertIn('OSTypeAlloc(B2LBattery)', pe)
        self.assertIn('bat->start(this)', pe)
        self.assertIn('off (b2l_battery=0)', pe)

    def test_cpu_no_longer_starts_the_old_gpio_battery(self):
        cpu = self.read('platform/s10/kernel/B2LCPU.cpp')
        self.assertNotIn('#include "B2LBattery.h"', cpu)
        self.assertNotIn('b2l_battery_probe()', cpu)
        self.assertIn('#include "B2LHaptic.h"', cpu)
        self.assertIn('#include "B2LUsb.h"', cpu)

    def test_hsi2c_battery_has_expected_devices_and_boot_args(self):
        bat = self.read('drivers/battery/B2LBattery.h')
        self.assertIn('#define B2L_BAT_I2C_PA     0x15D60000ULL', bat)
        self.assertIn('#define B2L_BAT_FG         0x36', bat)
        self.assertIn('#define B2L_BAT_CHG        0x69', bat)
        self.assertIn('#include "B2LBatteryTemp.h"', bat)
        self.assertIn('PE_parse_boot_argn("b2l_chg_wdt"', bat)
        self.assertIn('PE_parse_boot_argn("b2l_chg_ilim"', bat)
        self.assertIn('class B2LBattery : public IOPMPowerSource', bat)
        self.assertIn('b2l_batt_reg_read', bat)
        self.assertIn('b2l_batt_reg_write', bat)
        self.assertIn('b2l_batt_peripherals', bat)

    def test_haptic_shares_hsi2c_instead_of_old_gpio_globals(self):
        hap = self.read('drivers/haptic/B2LHaptic.h')
        self.assertIn('b2l_batt_reg_read', hap)
        self.assertIn('b2l_batt_reg_write', hap)
        self.assertIn('extern "C" void b2l_haptic_start', hap)
        for stale in ('b2l_batt_begin', 'b2l_i2c_write', 'b2l_max_bus', 'b2l_max_lock', 'b2l_max_dead', 'BATT_MCONFIG', 'BATT_MAIN1'):
            self.assertNotIn(stale, hap)

    def test_usb_probe_has_its_own_mmio_helper_and_external_linkage(self):
        usb = self.read('drivers/usb/B2LUsb.h')
        self.assertIn('static inline uint32_t b2l_usb_rd', usb)
        self.assertIn('extern "C" void b2l_usb_probe', usb)
        self.assertNotIn('b2l_batt_rd', usb)

    def test_board_battery_capacities(self):
        cfg = self.read('platform/s10/kernel/b2l_board_config.h')
        self.assertIn('#define B2L_BATTERY_MAH       3100u', cfg)
        self.assertIn('#define B2L_BATTERY_MAH       3400u', cfg)
        self.assertIn('#define B2L_BATTERY_MAH       4100u', cfg)

if __name__ == '__main__':
    unittest.main()
