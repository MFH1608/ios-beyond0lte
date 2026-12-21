#!/usr/bin/env python3
"""Brightness checks for the S10e port: panel profile, 16.16 requests, crash guard and the host DCS test.

The S10e panel is an S6E3FA7 (1080x2280, vtotal 2304, normal AOR 0x0014..0x08D4); the local B1L code was
written for the S10/S10+ S6E3HA9. These checks keep the S10e table, the brightness-nits normalisation and
the build-26 crash guard in place, then compile and run tests/test-panel-dcs.cpp against fake DSIM registers.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class BrightnessPortTests(unittest.TestCase):
    def read(self, rel):
        return (ROOT / rel).read_text()

    def test_s10e_panel_profile(self):
        cfg = self.read('platform/s10/kernel/b2l_board_config.h')
        s10e = cfg.split('#elif defined(B2L_BOARD_BEYOND1LTE)')[0]
        self.assertIn('#define B2L_PANEL_S6E3FA7     1', s10e)
        self.assertIn('#define B2L_PANEL_VTOTAL      2304u', s10e)
        self.assertIn('#define B2L_AOR_MIN           0x0014u', s10e)
        self.assertIn('#define B2L_AOR_MAX           0x08D4u', s10e)
        self.assertIn('#define B2L_AOR_MEDIUM        0x04B2u', s10e)

    def test_s10e_aor_table_spans_the_normal_range(self):
        panel = self.read('drivers/display/B2LPanel.h')
        table = panel.split('#if defined(B2L_PANEL_S6E3FA7)')[1].split('#else')[0]
        values = [int(v) for v in table.split('{', 1)[1].split('}', 1)[0].replace('\n', ' ').replace(',', ' ').split()]
        self.assertEqual(len(values), 64)
        self.assertTrue(all(a >= 0x0014 and a <= 0x08D4 for a in values))
        self.assertEqual(values, sorted(values, reverse=True))
        self.assertLessEqual(values[0], 0x08D4)
        self.assertLessEqual(values[0] - 0x08D4, 4)      # starts at the darkest entry
        self.assertLessEqual(0x0014 - values[-1], 4)     # ends at the brightest entry

    def test_requests_are_16_16_nits_not_raw_millinits(self):
        panel = self.read('drivers/display/B2LPanel.h')
        fb = self.read('gpu/kernel/B2LFramebuffer.cpp')
        self.assertIn('static inline uint32_t b2l_bl_nits_from_raw(uint64_t v)', panel)
        self.assertIn('if (v <= 2000) v <<= 16;', panel)
        self.assertIn('b2l_panel_request(b2l_bl_nits_from_raw(nits->unsigned64BitValue()), false)', fb)
        self.assertIn('b2l_panel_request(b2l_bl_nits_from_raw(kept->unsigned64BitValue()), true)', fb)

    def test_backboardd_crash_removes_the_backlight_service(self):
        fb = self.read('gpu/kernel/B2LFramebuffer.cpp')
        patch = self.read('kernel/patches/ipc-diag.patch')
        self.assertIn('static AppleARMBacklight * volatile b2l_backlight_service;', fb)
        self.assertIn('b2l_backlight_client_crashed(const char *who)', fb)
        self.assertIn('__atomic_exchange_n(&b2l_backlight_service', fb)
        self.assertIn('bl->terminate();', fb)
        self.assertIn('__atomic_store_n(&b2l_backlight_service, bl, __ATOMIC_RELEASE);', fb)
        self.assertIn('b2l_backlight_client_crashed(p->p_comm);', patch)
        self.assertIn('!strncmp(p->p_comm, "backboardd", 10)', patch)
        # Build 34: only a backboardd crash in its first minute removes the service.
        self.assertIn('b2l_proc_age_ms(p) < 60000', patch)

    def test_panel_dcs_host_test(self):
        with tempfile.TemporaryDirectory() as td:
            exe = Path(td) / 'test-panel-dcs'
            subprocess.run(['clang++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror',
                            '-Wno-unused-function', '-fsanitize=address,undefined',
                            '-I', str(ROOT / 'tests/panel-stub'), '-I', str(ROOT / 'platform/s10/kernel'),
                            str(ROOT / 'tests/test-panel-dcs.cpp'), '-o', str(exe)], check=True)
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
        self.assertIn('test-panel-dcs: ok', out)


if __name__ == '__main__':
    unittest.main()
