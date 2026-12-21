#!/usr/bin/env python3
"""Round-trip the split DTB secret helper used by .github/workflows/build-boot.yml."""
from pathlib import Path
import base64
import lzma
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / 'scripts/ci-dtb-secrets.py'


class CiDtbSecretTests(unittest.TestCase):
    def run_helper(self, dtb, board, parts=4):
        out = Path(self.tmp.name) / 'secrets'
        r = subprocess.run([sys.executable, str(HELPER), str(dtb), '--board', board,
                            '--parts', str(parts), '--output-dir', str(out)],
                           capture_output=True, text=True)
        return r, out

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dtb = Path(self.tmp.name) / 'live.dtb'
        self.data = struct.pack('>I', 0xd00dfeed) + b'\0' * 20 + b'BEYOND0LTE\0' + b'\0' * 64
        self.dtb.write_bytes(self.data)

    def test_split_secrets_roundtrip(self):
        r, out = self.run_helper(self.dtb, 'beyond0lte')
        self.assertEqual(r.returncode, 0, r.stderr)
        blob = ''.join((out / f'B2L_DTB_B64_{i}.txt').read_text() for i in range(1, 5))
        self.assertEqual(lzma.decompress(base64.b64decode(blob)), self.data)
        for i in range(1, 5):
            self.assertLessEqual(len((out / f'B2L_DTB_B64_{i}.txt').read_text()), 48000)

    def test_two_parts_remove_stale_extra_secrets(self):
        r, out = self.run_helper(self.dtb, 'beyond0lte', parts=4)
        self.assertEqual(r.returncode, 0, r.stderr)
        r, out = self.run_helper(self.dtb, 'beyond0lte', parts=2)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue((out / 'B2L_DTB_B64_2.txt').is_file())
        self.assertFalse((out / 'B2L_DTB_B64_3.txt').exists())
        self.assertFalse((out / 'B2L_DTB_B64_4.txt').exists())

    def test_rejects_wrong_board_and_non_fdt(self):
        r, _ = self.run_helper(self.dtb, 'beyond2lte')
        self.assertNotEqual(r.returncode, 0)
        bad = Path(self.tmp.name) / 'bad.dtb'
        bad.write_bytes(b'not a device tree BEYOND0LTE')
        r, _ = self.run_helper(bad, 'beyond0lte')
        self.assertNotEqual(r.returncode, 0)


if __name__ == '__main__':
    unittest.main()
