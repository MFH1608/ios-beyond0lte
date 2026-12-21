#!/usr/bin/env python3
"""S10e diagnostic/regression checks ported from the reference branch.

- Build 31: Wi-Fi firmware roaming is off by default (roam_off 1), because the host
  does the WPA2 handshake once per join; b2l_wifi_roam=1 restores firmware roaming.
- Build 29: a process killed by SpringBoard/RunningBoard for hanging (exit reason
  namespace 10 or 15, typically 0x8badf00d) logs its user registers and a 24-frame
  user backtrace, 6 per boot; boot-arg b2l_hang_bt=0 turns it off.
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

    def test_loader_traces_interrupt_masked_timeouts(self):
        # Build 18: the Exynos 26 MHz timebase makes XNU's 12000-tick limit 461 us; the
        # load-limited clocks made the kernel panic. Trace instead of panicking.
        loader = self.read('boot/xnuloader/XnuLoader/XnuLoader.c')
        self.assertIn('interrupt-masked-debug-mode=1', loader)

    def test_springboard_dylib_allows_translated_code_words(self):
        # Build 17: "B2L SB: dylib publication error=5" while SpringBoard loaded the dylib.
        seed = self.read('kernel/overlay/bsd/kern/b2l_userspace_seed.h')
        self.assertIn('data==b2l_apps_executable||data==b2l_sb_dylib', seed)

    def test_watchdog_hang_backtrace(self):
        patch = self.read('kernel/patches/ipc-diag.patch')
        self.assertIn('b2l_trace_hang(proc_t p, struct uthread *ut)', patch)
        self.assertIn('PE_parse_boot_argn("b2l_hang_bt", &v, sizeof(v))', patch)
        self.assertIn('OS_REASON_SPRINGBOARD && r->osr_namespace != OS_REASON_RUNNINGBOARD', patch)
        self.assertIn('TAILQ_FIRST(&p->p_uthlist) == ut', patch)
        self.assertIn('backtrace_user(bt, 24, NULL, &info)', patch)
        self.assertIn('b2l_trace_hang(p, ut);', patch)
        self.assertIn('B2L HANG:', patch)
        self.assertIn('B2L HANG BT:', patch)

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
