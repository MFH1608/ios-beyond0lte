#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Install a live merged DTB as Resources/DTBs/{board}.dtb for the firmware build.

Input: a flattened DTB (dump/android.dtb or dump/live.dtb) or a dump directory
containing dtb/android.dtb (as produced by a recovery dump). The file is
validated as an FDT whose model names the selected board, then copied into
boot/firmware/mu/overlay/Resources/DTBs/{board}.dtb so that
`tools/srctree.py boot/firmware/mu assemble` and package-boot.py find it.
The DTB is phone-specific and ignored by git (*.dtb): never publish it.
"""
import argparse
from pathlib import Path
import shutil
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import b2l_board

MARKERS = {'beyond0lte': b'BEYOND0LTE', 'beyond1lte': b'BEYOND1LTE', 'beyond2lte': b'BEYOND2LTE'}


def find_dtb(path):
    if path.is_dir():
        for candidate in (path / 'dtb/android.dtb', path / 'dump/dtb/android.dtb',
                          path / 'android.dtb', path / 'live.dtb'):
            if candidate.is_file():
                return candidate
        raise SystemExit(f'no dtb/android.dtb, android.dtb or live.dtb under {path}')
    if not path.is_file():
        raise SystemExit(f'{path} is not a file')
    return path


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source', type=Path, help='live merged DTB or a directory containing dtb/android.dtb')
    p.add_argument('--board', default=None, help='target board (default: B2L_BOARD or beyond0lte)')
    a = p.parse_args()
    board = a.board or b2l_board.board()
    if board not in MARKERS:
        p.error(f'unknown board {board!r}')
    source = find_dtb(a.source)
    data = source.read_bytes()
    if len(data) < 40 or struct.unpack_from('>I', data)[0] != 0xd00dfeed:
        p.error(f'{source} is not a flattened device tree')
    marker = MARKERS[board]
    if marker not in data:
        p.error(f'{source} does not describe {board} (missing {marker.decode()})')
    if len(data) > 1024 * 1024:
        p.error(f'{source} is too large for the BOOT DTB slot ({len(data)} bytes)')
    root = Path(__file__).resolve().parents[1]
    dest = root / f'boot/firmware/mu/overlay/Resources/DTBs/{board}.dtb'
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, dest)
    stale = dest.with_suffix('.dts')
    if stale.exists():
        stale.unlink()
    print(f'Installed {source} -> {dest} ({len(data)} bytes, {board})')
    print('Phone-specific file: keep it out of git; rebuild the firmware with scripts/build-boot-firmware.sh')


if __name__ == '__main__':
    main()
