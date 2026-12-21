#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Derive a Galaxy S10e / S10 UEFI platform package from the S10+ overlay.

Run on a disposable Mu-Silicium tree that already contains the beyond2lte
overlay. The hardware sources (memory map, UFS, HSI2C touch, keypad) are kept
unchanged: on Exynos 9820 the S10e/S10/S10+ share reserved memory holes (the
high-bank split differs only in size, see platform/s10/memory), UFS, HSI2C10 /
sec_ts, GPA keys, SPEEDY/PMIC and DECON nodes. Only the platform identity,
SMBIOS strings, framebuffer geometry, the appended DTB and the boot
configuration name differ.

--board beyond0lte (default, Galaxy S10e) or beyond1lte (Galaxy S10).
The upstream beyond1ltePkg is replaced: its DXE heap overlaps the 0xCA000000
display reservation, which the S10+ memory map already corrects.

This repository already ships the derived beyond0ltePkg in
boot/firmware/mu/overlay/Platforms/Samsung/beyond0ltePkg, so a normal build
only needs the DTB (scripts/install-live-dtb.py). This script rebuilds the
package inside the disposable tree and installs the DTB there.
"""
import argparse
from pathlib import Path
import shutil
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import b2l_board

SOURCE = 'beyond2lte'
SOURCE_GUID = '556BDA6E-EBC8-4D8F-8EA6-DAA2D7AD7A68'
SOURCE_PACKAGE_GUID = '77A1BDCE-7345-4B7D-AE53-D803AD66D1E8'
BOARDS = {
    'beyond1lte': {
        'guid': '4E670446-C67E-4FEB-8D15-A0A05C824B80',
        'package_guid': '0D4A7C2E-5B91-4F36-8E7A-1C6D9B3F2A50',
        'smbios': (('"Galaxy S10+"', '"Galaxy S10"'),
                   ('"Galaxy_S10+_beyond2lte"', '"Galaxy_S10_beyond1lte"')),
        'dn': ('Galaxy S10+', 'Galaxy S10'),
        'dtb_marker': b'BEYOND1LTE',
        'framebuffer': None,
    },
    'beyond0lte': {
        'guid': '7F0C2B5A-9E4D-4A31-8B60-0B3E0D0E70F1',
        'package_guid': '2B8E6D4A-7C1F-4E93-A5D0-9C3B6F2E8A41',
        'smbios': (('"Galaxy S10+"', '"Galaxy S10e"'),
                   ('"Galaxy_S10+_beyond2lte"', '"Galaxy_S10e_beyond0lte"')),
        'dn': ('Galaxy S10+', 'Galaxy S10e'),
        'dtb_marker': b'BEYOND0LTE',
        'framebuffer': ('1080', '2280'),
    },
}
TEXT_SUFFIXES = {'.c', '.h', '.S', '.inf', '.inc', '.dsc', '.fdf', '.dec', '.py', '.md'}
BUILD_SUFFIXES = {'.dsc', '.fdf', '.inf', '.inc', '.dec', '.py'}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--mu', type=Path, required=True, help='disposable Mu-Silicium tree with the beyond2lte overlay')
    p.add_argument('--dtb', type=Path, required=True,
                   help='merged live DTB (dtb.img base + DTBO) of the target board')
    p.add_argument('--board', choices=sorted(BOARDS), default=None,
                   help='target board (default: B2L_BOARD or beyond0lte)')
    a = p.parse_args()
    name = a.board or b2l_board.board()
    spec = BOARDS[name]
    root = a.mu.resolve()
    if not (root / 'Mu_Basecore').is_dir():
        p.error('--mu must be a Mu-Silicium build tree')
    source = root / f'Platforms/Samsung/{SOURCE}Pkg'
    target = root / f'Platforms/Samsung/{name}Pkg'
    dsc = source / f'{SOURCE}.dsc'
    if not dsc.is_file() or SOURCE_GUID not in dsc.read_text():
        p.error('the beyond2lte overlay is not applied to this tree')
    dtb = a.dtb.read_bytes()
    if len(dtb) < 40 or struct.unpack_from('>I', dtb)[0] != 0xd00dfeed:
        p.error('--dtb is not a flattened device tree')
    if spec['dtb_marker'] not in dtb:
        p.error(f'--dtb does not describe {name}')

    if target.exists():
        shutil.rmtree(target)
    shutil.copytree(source, target)
    for suffix in ('dsc', 'fdf', 'dec'):
        (target / f'{SOURCE}.{suffix}').rename(target / f'{name}.{suffix}')
    for path in target.rglob('*'):
        if not path.is_file() or path.suffix not in TEXT_SUFFIXES:
            continue
        text = path.read_text()
        new = text
        if path.name == f'{name}.dec':
            new = new.replace(SOURCE_PACKAGE_GUID, spec['package_guid'])
        if path.name == f'{name}.dsc':
            new = new.replace(SOURCE_GUID, spec['guid'])
            for old, replacement in spec['smbios']:
                new = new.replace(old, replacement)
            if spec['framebuffer']:
                width, height = spec['framebuffer']
                for pcd, value in (('PcdFrameBufferWidth', width), ('PcdFrameBufferHeight', height)):
                    import re
                    new, n = re.subn(rf'({pcd}\|)\d+', rf'\g<1>{value}', new)
                    if n != 1:
                        p.error(f'{pcd} appears {n} times in {SOURCE}.dsc')
        old_dn, new_dn = spec['dn']
        new = new.replace(f'{old_dn} ({SOURCE})', f'{new_dn} ({name})')
        new = new.replace(f'{old_dn} {SOURCE}', f'{new_dn} {name}')
        if spec['framebuffer']:
            new = new.replace('1440x3040', '%sx%s' % spec['framebuffer'])
        new = new.replace(f'{SOURCE}Pkg', f'{name}Pkg')
        new = new.replace(f'samsung-{SOURCE}', f'samsung-{name}')
        new = new.replace(f'{name}Pkg/{SOURCE}.', f'{name}Pkg/{name}.')
        new = new.replace(SOURCE, name)
        if new != text:
            path.write_text(new)

    dsc_text = (target / f'{name}.dsc').read_text()
    needles = [spec['guid'], f'PLATFORM_NAME                  = {name}',
               f'{name}Pkg/{name}.fdf', spec['smbios'][0][1], spec['smbios'][1][1]]
    if spec['framebuffer']:
        needles += [f'PcdFrameBufferWidth|{spec["framebuffer"][0]}',
                    f'PcdFrameBufferHeight|{spec["framebuffer"][1]}']
    for needle in needles:
        if needle not in dsc_text:
            p.error(f'{name}.dsc is missing {needle!r}')
    dec_text = (target / f'{name}.dec').read_text()
    if spec['package_guid'] not in dec_text or SOURCE_PACKAGE_GUID in dec_text:
        p.error(f'{name}.dec package GUID was not updated')
    leftovers = [str(path.relative_to(target)) for path in target.rglob('*')
                 if path.is_file() and path.suffix in BUILD_SUFFIXES and SOURCE in path.read_text()]
    if leftovers:
        p.error(f'{SOURCE} references remain in build files: ' + ', '.join(leftovers))

    configs = root / 'Resources/Configs'
    if SOURCE != name:
        shutil.copyfile(configs / f'{SOURCE}.toml', configs / f'{name}.toml')
    (root / f'Resources/DTBs/{name}.dtb').write_bytes(dtb)
    stale = root / f'Resources/DTBs/{name}.dts'
    if stale.exists():
        stale.unlink()
    print(f'Prepared {target} from the {SOURCE} overlay; DTB {len(dtb)} bytes')


if __name__ == '__main__':
    main()
