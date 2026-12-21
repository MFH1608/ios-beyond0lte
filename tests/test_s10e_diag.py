#!/usr/bin/env python3
"""S10e diagnostic/regression checks ported from the reference branch.

- Build 31: Wi-Fi firmware roaming is off by default (roam_off 1), because the host
  does the WPA2 handshake once per join; b2l_wifi_roam=1 restores firmware roaming.
- Build 34: any process dying within 3 s of its start is logged once (twice per name,
  12 names, 30 lines total) with status, exit reason and a user backtrace; boot-arg
  b2l_short_bt=0 turns it off.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

class S10eDiagTests(unittest.TestCase):
    def read(self, rel):
        return (ROOT / rel).read_text()

    def test_wifi_roam_off_workaround(self):
        wifi = self.read('drivers/wifi/B2LWifi.cpp')
        self.assertIn('PE_parse_boot_argn("b2l_wifi_roam", &roam, sizeof(roam))', wifi)
        self.assertIn('b2l_wifi_iovar_int(d, "roam_off", roam ? 0u : 1u)', wifi)
        self.assertIn('B2L WIFI IOCTL: roam_off %u status=%d', wifi)

    def test_short_lived_process_trace(self):
        patch = self.read('kernel/patches/ipc-diag.patch')
        self.assertIn('b2l_proc_age_ms(proc_t p)', patch)
        self.assertIn('b2l_trace_shortlife(proc_t p, int rv, struct uthread *ut)', patch)
        self.assertIn('PE_parse_boot_argn("b2l_short_bt", &v, sizeof(v))', patch)
        self.assertIn('if (age > 3000) return;', patch)
        self.assertIn('b2l_trace_shortlife(p, rv, ut);', patch)
        self.assertIn('B2L SHORTLIFE:', patch)

    def test_jit_refusal_and_audio_bluetooth_are_already_present(self):
        # Inherited from the newer local upstream; keep the S10e kill switches intact.
        patch = self.read('kernel/patches/arm64e.patch')
        self.assertIn('b2l_wk_jit', patch)
        self.assertIn('com.apple.WebKit', patch)
        self.assertTrue((ROOT / 'kernel/overlay/bsd/kern/b2l_audio_seed.h').exists())
        self.assertTrue((ROOT / 'kernel/overlay/bsd/kern/b2l_bt_seed.h').exists())
        self.assertTrue((ROOT / 'userland/b2l-bluetool.c').exists())

if __name__ == '__main__':
    unittest.main()
