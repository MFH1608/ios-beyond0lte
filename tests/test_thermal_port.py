#!/usr/bin/env python3
"""Clocks and thermal checks for the S10e port: load governor, S10e defaults and the host thermal test.

S10e build 18 added the 100 ms load limit in the thermal thread (busiest CPU per cluster from
PROCESSOR_CPU_LOAD_INFO, target 80 % busy, back to base at 90 %, bottom 400/500/500 MHz, boot-arg
b2l_governor=0); build 24 raised the thermal thresholds to 75/70/85 C. S10/S10+ keep the newer local
B1L tuning (A55 fixed at 1456 MHz, 83/80/95 C). The host test in tests/test_thermal.c covers both
the throttle rule (including the B1L-0319 falling-temperature hold) and the load-limit helpers.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class ThermalPortTests(unittest.TestCase):
    def read(self, rel):
        return (ROOT / rel).read_text()

    def test_board_profiles(self):
        cfg = self.read('platform/s10/kernel/b2l_board_config.h')
        s10e, rest = cfg.split('#elif defined(B2L_BOARD_BEYOND1LTE)', 1)
        self.assertIn('#define B2L_A55_TARGET_KHZ    1846000u', s10e)
        self.assertIn('#define B2L_THERMAL_HI_C      75', s10e)
        self.assertIn('#define B2L_THERMAL_LO_C      70', s10e)
        self.assertIn('#define B2L_THERMAL_CRIT_C    85', s10e)
        self.assertIn('#define B2L_A55_FIXED_CLOCK   0', s10e)
        for branch in rest.split('#elif defined(B2L_BOARD_BEYOND2LTE)'):
            self.assertIn('#define B2L_A55_TARGET_KHZ    1456000u', branch)
            self.assertIn('#define B2L_THERMAL_HI_C      83', branch)
            self.assertIn('#define B2L_THERMAL_LO_C      80', branch)
            self.assertIn('#define B2L_THERMAL_CRIT_C    95', branch)
            self.assertIn('#define B2L_A55_FIXED_CLOCK   1', branch)

    def test_load_governor_is_wired(self):
        hdr = self.read('platform/s10/kernel/B2LThermal.h')
        cpu = self.read('platform/s10/kernel/B2LCPU.cpp')
        for fn in ('b2l_load_level', 'b2l_load_settle', 'b2l_load_slowest'):
            self.assertIn(fn, hdr)
            self.assertIn(fn, cpu)
        self.assertIn('b2l_cluster_busy(busy)', cpu)
        self.assertIn('processor_info(p, PROCESSOR_CPU_LOAD_INFO', cpu)
        self.assertIn('PE_parse_boot_argn("b2l_governor", &governor', cpu)
        self.assertIn('static const uint32_t load_min_khz[3] = { 400000, 500000, 500000 };', cpu)
        self.assertIn('b2l_load_level(t[c].rate, t[c].count, sent[c], busy[c], base[c], slowest[c], 800, 900)', cpu)
        self.assertIn('b2l_load_settle(ld[c], want, &slower[c], 3)', cpu)
        self.assertIn('uint64_t wait_ns = next > now ? next - now : 0;', cpu)
        self.assertIn('if (ms > 100) ms = 100;', cpu)
        self.assertIn('IOSleep(ms);', cpu)
        self.assertIn('target[3] = { B2L_A55_TARGET_KHZ, 2210000, 2080000 }', cpu)
        self.assertIn('int hi = B2L_THERMAL_HI_C, lo = B2L_THERMAL_LO_C, crit = B2L_THERMAL_CRIT_C;', cpu)
        self.assertIn('B2L_A55_FIXED_CLOCK', cpu)

    def test_thermal_host_test(self):
        with tempfile.TemporaryDirectory() as td:
            exe = Path(td) / 'test_thermal'
            subprocess.run(['clang', '-O1', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined',
                            str(ROOT / 'tests/test_thermal.c'), '-o', str(exe)], check=True)
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
        self.assertIn('fails=0', out)

if __name__ == '__main__':
    unittest.main()
