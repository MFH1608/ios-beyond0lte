#!/usr/bin/env python3
"""Board table, loader RAM ceiling and display profile, without device access."""
import os
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import b2l_board


class BoardProfileTests(unittest.TestCase):
    def test_default_is_beyond0lte(self):
        old = os.environ.pop('B2L_BOARD', None)
        try:
            self.assertEqual(b2l_board.board(), 'beyond0lte')
            p = b2l_board.profile('beyond0lte')
            self.assertEqual(p['model'], 'SM-G970F')
            self.assertEqual(p['ram_gb'], 6)
            self.assertEqual(p['ram_end'], 0x97E000000)
            self.assertIn((0x980000000, 0x80000000), p['absent_ddr'])
            self.assertEqual(p['fb_logical'], (880, 1912))
            self.assertEqual(p['display_scale'], 2)
        finally:
            if old is not None:
                os.environ['B2L_BOARD'] = old

    def test_absent_ddr_tracks_each_dram_end(self):
        # The firmware map is the 8 GiB external map on every board; the upper
        # 2 GiB are absent on the 6 GiB S10e.
        self.assertIn((0x980000000, 0x80000000),
                      b2l_board.profile('beyond0lte')['absent_ddr'])
        for board in ('beyond1lte', 'beyond2lte'):
            self.assertNotIn((0x980000000, 0x80000000),
                             b2l_board.profile(board)['absent_ddr'])
            self.assertIn((0xBAB00000, 0x5500000),
                          b2l_board.profile(board)['absent_ddr'])
            self.assertIn((0xE0000000, 0x1900000),
                          b2l_board.profile(board)['absent_ddr'])

    def test_shell_assignments(self):
        env = dict(os.environ, B2L_BOARD='beyond0lte')
        out = subprocess.run([sys.executable, str(ROOT / 'scripts/b2l_board.py'), 'shell'],
                             capture_output=True, text=True, env=env, check=True).stdout
        self.assertIn('B2L_BOARD=beyond0lte\n', out)
        self.assertIn('B2L_MODEL=SM-G970F\n', out)
        self.assertIn('B2L_BOOT_DEV=/dev/block/sda14\n', out)
        self.assertIn('B2L_BOOT_BYTES=57671680\n', out)
        self.assertIn('B2L_SYSTEM_DEV=/dev/block/sda25\n', out)
        self.assertIn('B2L_SYSTEM_BYTES=5976883200\n', out)
        self.assertIn('B2L_USERDATA_DEV=/dev/block/sda31\n', out)
        self.assertIn('B2L_USERDATA_BYTES=119126622208\n', out)
        self.assertIn('B2L_RAM_ALLOW_END=0x97E000000ULL\n', out)
        self.assertIn('B2L_FB_LOGICAL=880x1912\n', out)
        self.assertIn('B2L_DISPLAY_SCALE=2\n', out)

    def test_loader_and_kernel_share_the_ceiling_macro(self):
        common = (ROOT / 'platform/s10/memory/b2l_ram_ranges.h').read_text()
        self.assertIn('#define B2L_RAM_ALLOW_END 0x9FD800000ULL', common)
        self.assertIn('{0x88ad00000ULL,B2L_RAM_ALLOW_END-0x88ad00000ULL}', common)
        arena = (ROOT / 'boot/xnuloader/XnuLoader/Arena.h').read_text()
        self.assertIn('#define B2L_RAM_END   B2L_RAM_ALLOW_END', arena)
        dsc = (ROOT / 'boot/xnuloader/B2LXnuPkg.dsc').read_text()
        self.assertIn('DEFINE B2L_RAM_ALLOW_END', dsc)
        self.assertIn('-DB2L_RAM_ALLOW_END=$(B2L_RAM_ALLOW_END)', dsc)
        build = (ROOT / 'scripts/build-efi.sh').read_text()
        self.assertIn('b2l_board.py" shell', build)
        self.assertIn('B2L_RAM_ALLOW_END=$(board_value B2L_RAM_ALLOW_END)', build)

    def test_memory_profiles_exist_for_each_board(self):
        for board, p in b2l_board.BOARDS.items():
            evidence = ROOT / b2l_board.memory_profile(board)
            self.assertTrue(evidence.is_file(), evidence)


if __name__ == '__main__':
    unittest.main()