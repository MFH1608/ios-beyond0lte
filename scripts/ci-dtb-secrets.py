#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Split a live DTB into xz-compressed base64 chunks for the CI repository secrets.

The GitHub Actions workflow (.github/workflows/build-boot.yml) reads
B2L_DTB_B64_1 .. B2L_DTB_B64_4, joins them, base64-decodes and xz-decompresses
the result. This helper writes one secret value per file under
out/ci-secrets/ (ignored by git) so the phone-specific DTB never enters the
repository or an artifact in plaintext.

  scripts/ci-dtb-secrets.py PATH/TO/live.dtb --board beyond0lte
"""
import argparse
import base64
import lzma
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import b2l_board

ROOT = Path(__file__).resolve().parents[1]
MARKERS = {'beyond0lte': b'BEYOND0LTE', 'beyond1lte': b'BEYOND1LTE', 'beyond2lte': b'BEYOND2LTE'}
SECRET_LIMIT = 48000

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('dtb', type=Path, help='live flattened DTB for the selected board')
    p.add_argument('--board', choices=sorted(MARKERS), default=None,
                   help='target board (default: B2L_BOARD or beyond0lte)')
    p.add_argument('--parts', type=int, default=4, choices=range(1, 5),
                   help='number of B2L_DTB_B64_* secrets to produce (workflow reads 1..4)')
    p.add_argument('--output-dir', type=Path, default=ROOT / 'out/ci-secrets')
    a = p.parse_args()
    board = a.board or b2l_board.board()
    data = a.dtb.read_bytes()
    if len(data) < 40 or struct.unpack_from('>I', data)[0] != 0xd00dfeed:
        p.error(f'{a.dtb} is not a flattened device tree')
    if MARKERS[board] not in data:
        p.error(f'{a.dtb} does not describe {board} (missing {MARKERS[board].decode()})')
    if len(data) > 1024 * 1024:
        p.error(f'{a.dtb} is too large for the BOOT DTB slot ({len(data)} bytes)')
    packed = lzma.compress(data, format=lzma.FORMAT_XZ, preset=9 | lzma.PRESET_EXTREME)
    encoded = base64.b64encode(packed).decode('ascii')
    width = (len(encoded) + a.parts - 1) // a.parts
    chunks = [encoded[i:i + width] for i in range(0, len(encoded), width)]
    if len(chunks) != a.parts:
        p.error(f'could not split {len(encoded)} characters into {a.parts} parts')
    if max(map(len, chunks)) > SECRET_LIMIT:
        p.error(f'a part needs {max(map(len, chunks))} characters; GitHub secrets hold {SECRET_LIMIT}; use --parts 4')
    a.output_dir.mkdir(parents=True, exist_ok=True)
    try:
        a.output_dir.chmod(0o700)
    except OSError:
        pass
    for i in range(1, 5):
        path = a.output_dir / f'B2L_DTB_B64_{i}.txt'
        if i <= a.parts:
            path.write_text(chunks[i - 1])
            path.chmod(0o600)
        elif path.exists():
            path.unlink()
    print(f'{board}: {len(data)} bytes DTB -> {len(packed)} bytes xz -> {len(encoded)} base64 characters in {a.parts} secret part(s)')
    print(f'Wrote {a.output_dir}/B2L_DTB_B64_1.txt .. B2L_DTB_B64_{a.parts}.txt (mode 0600, ignored by git)')
    print('Set each file as the matching GitHub repository secret B2L_DTB_B64_N (Actions secrets), then delete the files.')
    print('The DTB is phone-specific: do not commit it or paste it into logs/issues.')

if __name__ == '__main__':
    main()
