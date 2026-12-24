#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Source checks for the CoreAudio work-interval operations port.

Darwin's os_workgroup_interval_{start,update,finish} use work_interval_ctl
operations 6/7/8.  Apple's open XNU answers ENOTSUP; CoreAudio retries every
I/O cycle and logs errors.  Only threads whose existing work interval is
WORK_INTERVAL_TYPE_COREAUDIO get success, everything else keeps ENOTSUP.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def main():
    series = (ROOT / 'kernel/patches/series').read_text()
    line = next((l for l in series.splitlines() if l.startswith('work_interval.patch')), '')
    assert line, 'work_interval.patch missing from kernel/patches/series'
    for path in ('bsd/kern/sys_work_interval.c', 'osfmk/kern/work_interval.c', 'osfmk/kern/work_interval.h'):
        assert path in line, (path, line)
    patch = (ROOT / 'kernel/patches/work_interval.patch').read_text()
    assert 'diff --git a/bsd/kern/sys_work_interval.c' in patch
    assert 'diff --git a/osfmk/kern/work_interval.c' in patch
    assert 'diff --git a/osfmk/kern/work_interval.h' in patch
    assert 'case 6:\n+\tcase 7:\n+\tcase 8:' in patch
    assert 'kern_work_interval_type_of_thread(current_thread()) == WORK_INTERVAL_TYPE_COREAUDIO' in patch
    assert '+\t\treturn ENOTSUP;' in patch
    assert '\n \tdefault:\n \t\treturn ENOTSUP;' in patch
    # The helper must mask wi_create_flags and report LAST for no interval.
    assert 'wi_create_flags & WORK_INTERVAL_TYPE_MASK : WORK_INTERVAL_TYPE_LAST' in patch
    assert 'extern uint32_t\n+kern_work_interval_type_of_thread(thread_t thread);' in patch
    print('work interval port: series ownership, CoreAudio-only cases and helper declaration passed')
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
