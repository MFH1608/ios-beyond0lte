#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Extract the memory/reserved-memory DT evidence used by the XNU firmware profile.

Reads a live merged DTB (or a recovery dump directory with dtb/android.dtb) and
writes platform/s10/memory/{board}-{ram}g-dt.json with only the nodes and
properties prepare-boot-firmware.py consumes: /memory* reg, /reserved-memory
descendants (reg/size/alloc-ranges) and the address/size cell declarations.
The DTB is phone-specific and is not stored in the repository; only this small
filtered JSON is committed.
"""
import argparse
import json
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import b2l_board

MARKERS = {'beyond0lte': b'BEYOND0LTE', 'beyond1lte': b'BEYOND1LTE', 'beyond2lte': b'BEYOND2LTE'}
PROPS = {'reg', 'size', 'alloc-ranges', '#address-cells', '#size-cells'}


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


def parse_fdt(data):
    if len(data) < 40:
        raise ValueError('truncated FDT header')
    magic, total, off_struct, off_strings, off_memrsv, version = struct.unpack_from('>6I', data, 0)
    if magic != 0xd00dfeed:
        raise ValueError('not a flattened device tree')
    if total > len(data):
        raise ValueError('truncated FDT blob')
    if off_struct >= total or off_strings >= total:
        raise ValueError('FDT header offsets outside blob')

    def string_at(off):
        start = off_strings + off
        if start >= total:
            raise ValueError('FDT string offset outside blob')
        end = data.index(b'\0', start)
        return data[start:end].decode('ascii')

    tree, stack, pos = {}, [], off_struct
    while True:
        if pos + 4 > total:
            raise ValueError('truncated FDT structure block')
        (token,) = struct.unpack_from('>I', data, pos)
        pos += 4
        if token == 1:  # BEGIN_NODE
            end = data.index(b'\0', pos)
            name = data[pos:end].decode('ascii')
            pos = (end + 4) & ~3
            stack.append(name)
            path = '/' + '/'.join(n for n in stack if n)
            tree.setdefault(path, {})
        elif token == 2:  # END_NODE
            if not stack:
                raise ValueError('unbalanced FDT node end')
            stack.pop()
        elif token == 3:  # PROP
            length, nameoff = struct.unpack_from('>II', data, pos)
            pos += 8
            if pos + length > total:
                raise ValueError('FDT property outside blob')
            value = data[pos:pos + length]
            pos = (pos + length + 3) & ~3
            name = string_at(nameoff)
            path = '/' + '/'.join(n for n in stack if n)
            if path not in tree:
                raise ValueError(f'property outside a node: {name}')
            if name in PROPS:
                tree[path][name] = value.hex()
        elif token == 4:  # NOP
            continue
        elif token == 9:  # END
            break
        else:
            raise ValueError(f'bad FDT token {token} at {pos - 4}')
    if stack:
        raise ValueError('unterminated FDT node')
    return tree


def memory_only(tree):
    result = {}
    for path, props in tree.items():
        keep = path == '/' or path == '/reserved-memory' or \
            path.startswith('/memory') or path.startswith('/reserved-memory/')
        if not keep:
            continue
        selected = {name: value for name, value in props.items() if name in PROPS}
        if path != '/' and not selected:
            continue
        result[path] = selected
    return dict(sorted(result.items()))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source', type=Path, help='live merged DTB or a directory containing dtb/android.dtb')
    p.add_argument('--board', default=None, help='board name (default: B2L_BOARD or beyond0lte)')
    p.add_argument('--ram-gb', type=int, default=None, help='RAM variant label (default: B2L_RAM_GB or board default)')
    p.add_argument('--output', type=Path, help='output JSON path (default: platform/s10/memory/{board}-{ram}g-dt.json)')
    a = p.parse_args()
    board = a.board or b2l_board.board()
    if board not in MARKERS:
        p.error(f'unknown board {board!r}')
    ram_gb = a.ram_gb if a.ram_gb is not None else b2l_board.ram_gb(board)
    if ram_gb <= 0:
        p.error('RAM size must be positive')
    source = find_dtb(a.source)
    data = source.read_bytes()
    try:
        tree = parse_fdt(data)
    except (ValueError, struct.error) as error:
        p.error(f'{source}: {error}')
    marker = MARKERS[board]
    if marker not in data:
        p.error(f'{source} does not describe {board} (missing {marker.decode()})')
    profile = memory_only(tree)
    if not any(path.startswith('/memory') and 'reg' in props for path, props in profile.items()):
        p.error(f'{source} has no /memory reg node')
    if not any(path.startswith('/reserved-memory/') and 'reg' in props for path, props in profile.items()):
        p.error(f'{source} has no /reserved-memory reg nodes')
    root = Path(__file__).resolve().parents[1]
    output = a.output or root / f'platform/s10/memory/{board}-{ram_gb}g-dt.json'
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(profile, indent=1, sort_keys=True) + '\n')
    print(f'Wrote {output} ({len(profile)} nodes, {board}, {ram_gb} GiB)')


if __name__ == '__main__':
    main()
