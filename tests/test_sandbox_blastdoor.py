#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Host checks for kernel/overlay/bsd/kern/sandbox_blastdoor.h.

Request 2 ("is this process sandboxed?") must answer yes only for
MessagesBlastDoorService-style names, only with no named operation, only with
valid result/pid arguments, and only when sandbox_blastdoor is enabled.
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
#include "sandbox_blastdoor.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

int main(void)
{
	static const struct sandbox_check_args am_i = { .result = 0x16f000000ULL, .pid = 412, .operation = 0 };
	static const char *const yes[] = { "MessagesBlastDoorService", "MessagesBlastDoo", "BlastDoor", "SomeBlastDoorHelper" };
	static const char *const no[] = { "imagent", "SpringBoard", "launchd", "BlastDo", "Blast", "blastdoor", "BLASTDOOR", "" };
	struct sandbox_check_args args;

	for (unsigned i = 0; i < sizeof(yes) / sizeof(yes[0]); i++)
		CHECK(sandbox_blastdoor_sandboxed(&am_i, yes[i], 1) == 1);
	for (unsigned i = 0; i < sizeof(no) / sizeof(no[0]); i++)
		CHECK(sandbox_blastdoor_sandboxed(&am_i, no[i], 1) == 0);
	CHECK(sandbox_blastdoor_sandboxed(&am_i, NULL, 1) == 0);

	args = am_i; args.operation = 0x1c0004000ULL;
	CHECK(sandbox_blastdoor_sandboxed(&args, "MessagesBlastDoorService", 1) == 0);
	args = am_i; args.result = 0;
	CHECK(sandbox_blastdoor_sandboxed(&args, "MessagesBlastDoorService", 1) == 0);
	args = am_i; args.pid = 0;
	CHECK(sandbox_blastdoor_sandboxed(&args, "MessagesBlastDoorService", 1) == 0);
	args = am_i; args.pid = 0x80000000ULL;
	CHECK(sandbox_blastdoor_sandboxed(&args, "MessagesBlastDoorService", 1) == 0);
	args = am_i; args.pid = ~0ULL;
	CHECK(sandbox_blastdoor_sandboxed(&args, "MessagesBlastDoorService", 1) == 0);
	CHECK(sandbox_blastdoor_sandboxed(&am_i, "MessagesBlastDoorService", 0) == 0);
	puts("sandbox blastdoor: name/operation/argument/kill-switch rules passed");
	return 0;
}
'''

def main():
    if shutil.which('cc') is None:
        print('skip: no C compiler')
        return 77
    with tempfile.TemporaryDirectory(prefix='b2l-blastdoor-') as td:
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
