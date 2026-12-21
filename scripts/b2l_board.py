# SPDX-License-Identifier: BSD-2-Clause
"""Board selection shared by the packaging and recovery scripts.

B2L_BOARD selects the Samsung board. This fork defaults to the Galaxy S10e
(beyond0lte, SM-G970F); B2L_BOARD=beyond1lte / beyond2lte keeps the original
S10 / S10+ behaviour. The XNU kernel and EFI loader are shared across the
Exynos 9820 family: only the external UEFI platform, the appended DTB, the
panel/brightness profile and the identity guards differ.

B2L_RAM_GB overrides the memory profile variant (6 or 8 GiB on the S10e); the
default comes from the board table below.
"""
import os

DEFAULT_BOARD = 'beyond0lte'

BOARDS = {
    # Galaxy S10e. Live 6 GiB device dump 2026-12-20 (bootloader G970FXXUHHXJ1).
    'beyond0lte': {'model': 'SM-G970F', 'product': 'Galaxy S10e',
                   'userdata': '/dev/block/sda31', 'ram_gb': 6,
                   'display': (1080, 2280)},
    # Galaxy S10+ reference board.
    'beyond2lte': {'model': 'SM-G975F', 'product': 'Galaxy S10+',
                   'userdata': '/dev/block/sda31', 'ram_gb': 8,
                   'display': (1440, 3040)},
    # Galaxy S10. Same Exynos 9820 board family, DT revision 26: reserved
    # memory, HSI2C10 touch, GPA keys and panel controller match beyond2lte.
    'beyond1lte': {'model': 'SM-G973F', 'product': 'Galaxy S10',
                   'userdata': '/dev/block/sda34', 'ram_gb': 8,
                   'display': (1440, 3040)},
}


def board():
    name = os.environ.get('B2L_BOARD', DEFAULT_BOARD)
    if name not in BOARDS:
        raise SystemExit(f'unknown B2L_BOARD {name!r}; expected one of {sorted(BOARDS)}')
    return name


def model(name=None):
    return BOARDS[name or board()]['model']

def product(name=None):
    return BOARDS[name or board()]['product']


def userdata(name=None):
    return BOARDS[name or board()]['userdata']


def ram_gb(name=None):
    raw = os.environ.get('B2L_RAM_GB')
    if raw:
        if not raw.isdigit() or int(raw) <= 0:
            raise SystemExit(f'invalid B2L_RAM_GB {raw!r}')
        return int(raw)
    return BOARDS[name or board()]['ram_gb']


def display(name=None):
    return BOARDS[name or board()]['display']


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


if __name__ == '__main__':
    import sys
    field = sys.argv[1] if len(sys.argv) > 1 else 'board'
    value = {
        'board': board,
        'model': model,
        'product': product,
        'userdata': userdata,
        'ram_gb': ram_gb,
        'memory_profile': memory_profile,
        'package': platform_package,
    }.get(field)
    if value is None:
        raise SystemExit(f'unknown field {field!r}')
    result = value()
    if isinstance(result, tuple):
        result = 'x'.join(str(v) for v in result)
    print(result)
