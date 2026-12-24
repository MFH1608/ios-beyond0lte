#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Host checks for kernel/overlay/bsd/kern/memory_floor.h.

The header is only compiled into kern_exec.c with XNU, so exercise the same
floor rule (five daemons, only positive limits below the floor, memfloor=0
kill switch) as a standalone C program.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "memory_floor.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

int main(void)
{
	static const char *const ones[] = { "lsd", "installd", "pkd", "fileproviderd", "containermanagerd" };
	static const char *const others[] = { "SpringBoard", "launchd", "xpcproxy", "lsdx", "ls", "", "installd2", "Lsd", "pk" };
	int32_t active, inactive;

	for (unsigned i = 0; i < sizeof(ones) / sizeof(ones[0]); i++) {
		active = 16; inactive = 12;
		CHECK(memory_floor_raise(ones[i], MEMORY_FLOOR_DEFAULT_MB, &active, &inactive) == 1);
		CHECK(active == MEMORY_FLOOR_DEFAULT_MB && inactive == MEMORY_FLOOR_DEFAULT_MB);
	}
	for (unsigned i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
		active = 20; inactive = 20;
		CHECK(memory_floor_raise(others[i], 128, &active, &inactive) == 0);
		CHECK(active == 20 && inactive == 20);
	}
	active = 20; inactive = 20;
	CHECK(memory_floor_raise(NULL, 128, &active, &inactive) == 0 && active == 20);

	/* System limits (-1/0) are not limits of the daemon's own and stay as they are. */
	active = -1; inactive = 0;
	CHECK(memory_floor_raise("lsd", 128, &active, &inactive) == 0 && active == -1 && inactive == 0);
	active = -1; inactive = 12;
	CHECK(memory_floor_raise("lsd", 128, &active, &inactive) == 1 && active == -1 && inactive == 128);

	/* Limits at or above the floor are never lowered. */
	active = 128; inactive = 300;
	CHECK(memory_floor_raise("installd", 128, &active, &inactive) == 0 && active == 128 && inactive == 300);
	active = 127;
	CHECK(memory_floor_raise("installd", 128, &active, &inactive) == 1 && active == 128 && inactive == 300);

	/* memfloor=0, or a value too large to be a positive int32, disables the floor. */
	active = 16; inactive = 12;
	CHECK(memory_floor_raise("lsd", 0, &active, &inactive) == 0 && active == 16 && inactive == 12);
	CHECK(memory_floor_raise("lsd", (int32_t)4000000000u, &active, &inactive) == 0 && active == 16 && inactive == 12);
	CHECK(memory_floor_raise("lsd", 1, &active, &inactive) == 0 && active == 16);
	puts("memory floor: daemon set, limit rules and kill switch passed");
	return 0;
}
'''

def main():
    if shutil.which('cc') is None:
        print('skip: no C compiler')
        return 77
    with tempfile.TemporaryDirectory(prefix='b2l-memfloor-') as td:
        tmp = Path(td)
        c = tmp / 't.c'
        c.write_text(SRC)
        exe = tmp / 't'
        subprocess.run(['cc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror',
                        '-I', str(ROOT / 'kernel/overlay/bsd/kern'), str(c), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
