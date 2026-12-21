# SPDX-License-Identifier: BSD-2-Clause
"""Board selection shared by the packaging, firmware and recovery scripts.

B2L_BOARD selects the Samsung board. This fork defaults to the Galaxy S10e
(beyond0lte, SM-G970F); B2L_BOARD=beyond1lte / beyond2lte keeps the original
S10 / S10+ behaviour. The XNU kernel and EFI loader are shared across the
Exynos 9820 family: only the external UEFI platform, the appended DTB, the
loader's RAM ceiling and display profile, the panel/brightness profile and the
identity/partition guards differ.

B2L_RAM_GB overrides the memory profile variant (6 or 8 GiB on the S10e); the
default comes from the board table below. The shell tools read the same table
through `b2l_board.py shell`; tests/test_board_profiles.py keeps the values in
step with the build and firmware scripts.
"""
import os

DEFAULT_BOARD = 'beyond0lte'

BOARDS = {
    # Galaxy S10e. Live 6 GiB device dump 2026-12-20 (bootloader G970FXXUHHXJ1).
    # DRAM ends at 0x980000000; the upper 2 GiB of the 8 GiB external map are
    # absent DDR. el2_earlymem moved to 0x97E000000 (32 MiB). The iOS canvas
    # must be 880 x 1912 @2x as on the S10 (the iPhone17,2 layout): 750 x 1584
    # left the bottom of SpringBoard unrendered on the first S10e boot.
    'beyond0lte': {
        'model': 'SM-G970F', 'product': 'Galaxy S10e',
        'boot': ('/dev/block/sda14', 57671680),
        'system': ('/dev/block/sda25', 5976883200),
        'userdata': ('/dev/block/sda31', 119126622208),
        'ram_gb': 6,
        'ram_end': 0x97E000000,
        'absent_ddr': ((0xBAB00000, 0x5500000), (0xE0000000, 0x1900000),
                       (0x980000000, 0x80000000)),
        'display': (1080, 2280),
        'fb_logical': (880, 1912), 'display_scale': 2,
    },
    # Galaxy S10+ reference board. The panel is presented 1:1 at scale 3.
    'beyond2lte': {
        'model': 'SM-G975F', 'product': 'Galaxy S10+',
        'boot': ('/dev/block/sda14', 57671680),
        'system': ('/dev/block/sda25', 7340032000),
        'userdata': ('/dev/block/sda31', None),
        'ram_gb': 8,
        'ram_end': 0x9FD800000,
        'absent_ddr': ((0xBAB00000, 0x5500000), (0xE0000000, 0x1900000)),
        'display': (1440, 3040),
        'fb_logical': None, 'display_scale': 3,
    },
    # Galaxy S10. Same Exynos 9820 board family, DT revision 26: reserved
    # memory, HSI2C10 touch, GPA keys and panel controller match beyond2lte.
    'beyond1lte': {
        'model': 'SM-G973F', 'product': 'Galaxy S10',
        'boot': ('/dev/block/sda14', 57671680),
        'system': ('/dev/block/sda25', 7340032000),
        'userdata': ('/dev/block/sda34', 499641200640),
        'ram_gb': 8,
        'ram_end': 0x9FD800000,
        'absent_ddr': ((0xBAB00000, 0x5500000), (0xE0000000, 0x1900000)),
        'display': (1440, 3040),
        'fb_logical': (880, 1912), 'display_scale': 2,
    },
}

def board():
    name = os.environ.get('B2L_BOARD', DEFAULT_BOARD)
    if name not in BOARDS:
        raise SystemExit(f'unknown B2L_BOARD {name!r}; expected one of {sorted(BOARDS)}')
    return name

def profile(name=None):
    return BOARDS[name or board()]

def model(name=None):
    return profile(name)['model']

def product(name=None):
    return profile(name)['product']

def userdata(name=None):
    return profile(name)['userdata'][0]

def ram_gb(name=None):
    raw = os.environ.get('B2L_RAM_GB')
    if raw:
        if not raw.isdigit() or int(raw) <= 0:
            raise SystemExit(f'invalid B2L_RAM_GB {raw!r}')
        return int(raw)
    return profile(name)['ram_gb']

def display(name=None):
    return profile(name)['display']

def platform_package(name=None):
    return f'{name or board()}Pkg'

def memory_profile(name=None):
    """Repository-relative DT evidence file used by prepare-boot-firmware.py."""
    name = name or board()
    return f'platform/s10/memory/{name}-{ram_gb(name)}g-dt.json'

def identity_ok(getprop, name=None):
    """Accept the recovery only when its hardware model matches the board.

    ro.boot.em.model comes from the bootloader. ro.product.device can be
    rewritten by custom ROMs (ArtisanROM reports r13s), so it is accepted
    only as the legacy S10+ identity.
    """
    name = name or board()
    if getprop('ro.boot.em.model') == model(name):
        return True
    return name == 'beyond2lte' and getprop('ro.product.device') == 'beyond2lte'

def shell_assignments(name=None):
    """Shell variables for the build/flash helpers (scripts/build-efi.sh)."""
    name = name or board()
    p = profile(name)
    out = {'B2L_BOARD': name, 'B2L_MODEL': p['model'],
           'B2L_BOOT_DEV': p['boot'][0], 'B2L_BOOT_BYTES': str(p['boot'][1]),
           'B2L_RAM_ALLOW_END': '0x%XULL' % p['ram_end'],
           'B2L_DISPLAY_SCALE': str(p['display_scale'])}
    if p['system']:
        out.update(B2L_SYSTEM_DEV=p['system'][0], B2L_SYSTEM_BYTES=str(p['system'][1]))
    if p['userdata'][1] is not None:
        out.update(B2L_USERDATA_DEV=p['userdata'][0], B2L_USERDATA_BYTES=str(p['userdata'][1]))
    if p['fb_logical']:
        out['B2L_FB_LOGICAL'] = '%dx%d' % p['fb_logical']
    return out

if __name__ == '__main__':
    import sys
    args = sys.argv[1:]
    if args == ['shell']:
        for key, value in shell_assignments().items():
            print(f'{key}={value}')
        sys.exit(0)
    field = args[0] if args else 'board'
    value = {
        'board': board,
        'model': model,
        'product': product,
        'userdata': userdata,
        'ram_gb': ram_gb,
        'display': display,
        'memory_profile': memory_profile,
        'package': platform_package,
    }.get(field)
    if value is None:
        raise SystemExit(f'unknown field {field!r}')
    result = value()
    if isinstance(result, tuple):
        result = 'x'.join(str(v) for v in result)
    print(result)
