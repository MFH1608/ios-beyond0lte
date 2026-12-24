#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Build the host APFS tool and compare its reader with apfs.py on a fresh image."""
import pathlib, shutil, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
TOOLS = ROOT / 'tools/apfs'


def main():
    if shutil.which('cc') is None:
        print('skip: no C compiler')
        return 77
    with tempfile.TemporaryDirectory(prefix='b2l-apfs-tools-') as td:
        tmp = pathlib.Path(td)
        tool = tmp / 'apfs-tool'
        build = subprocess.run(['bash', str(TOOLS / 'build-tool.sh'), str(tool)],
                               cwd=ROOT, capture_output=True, text=True)
        if build.returncode != 0:
            if any(s in (build.stdout + build.stderr) for s in ('openssl/evp.h', 'No such file', 'not found')):
                print('skip: host APFS dependencies unavailable:', (build.stdout + build.stderr).strip()[:160])
                return 77
            sys.stderr.write(build.stdout + build.stderr)
            return build.returncode
        tree = tmp / 'root'
        (tree / 'sub').mkdir(parents=True)
        (tree / 'hello.txt').write_text('hello apfs\n')
        (tree / 'sub/nested.txt').write_text('nested file\n')
        image = tmp / 'test.apfs'
        subprocess.run([sys.executable, str(TOOLS / 'mkapfs.py'), '-o', str(image), f'vol={tree}'],
                       cwd=ROOT, check=True, capture_output=True, text=True)
        census = subprocess.run([str(tool), 'census', str(image)], cwd=ROOT, check=True,
                                capture_output=True, text=True).stdout
        want = [
            '/sub\t4\t040755\t0\t0\t0\t0000000000000000',
            '/sub/nested.txt\t8\t100644\t0\t0\t12\t74d8b4e88487b9d6',
            '/hello.txt\t8\t100644\t0\t0\t11\t7e976cac35cf519b',
        ]
        got = [line for line in census.splitlines() if line.startswith('/')]
        assert got == want, (got, want)
        for path, text in [('hello.txt', 'hello apfs\n'), ('sub/nested.txt', 'nested file\n')]:
            out = subprocess.run([str(tool), 'cat', str(image), '/' + path], cwd=ROOT,
                                 check=True, capture_output=True, text=True).stdout
            assert out == text, (path, out)
            py = subprocess.run([sys.executable, str(TOOLS / 'apfs.py'), 'cat', str(image), '/' + path],
                                cwd=ROOT, check=True, capture_output=True, text=True).stdout
            assert py == text, (path, py)
        result = subprocess.run(['bash', str(TOOLS / 'run-tests.sh'), str(image)], cwd=ROOT,
                                capture_output=True, text=True)
        sys.stdout.write(result.stdout[-1600:])
        assert result.returncode == 0, result.stderr
    print('APFS host tools: format offsets, sparse/fetch hole handling, C-vs-Python census and lookups passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
