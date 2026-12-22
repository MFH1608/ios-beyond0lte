#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Cross-build static aarch64 mkfs.hfsplus/fsck.hfsplus for the B2L iOS-aware
# OrangeFox/TWRP recovery ramdisk, from Apple's hfsprogs source on Linux.
#
# The build uses Zig's bundled musl + compiler-rt (no OpenSSL, no libuuid, no
# GCC cross toolchain), so the binaries are fully static and need no libraries
# in the recovery ramdisk.
#
#   build-recovery-tools.sh [OUTDIR]
#     OUTDIR defaults to out/recovery/root/sbin
#   ZIG=/path/to/zig tools/host/linux/build-recovery-tools.sh
#   ZIG_VENV=/path/to/venv tools/host/linux/build-recovery-tools.sh
#
# Needs: curl, tar, patch, make, file, and either a `zig` binary or uv/python
# (the script installs the `ziglang` wheel into ~/.cache/b2l-recovery/zigvenv).
set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
out=${1:-$repo/out/recovery/root/sbin}
case "$out" in /*) ;; *) out="$PWD/$out" ;; esac
work=${WORK:-$repo/out/host/recovery-tools}
cache=${XDG_CACHE_HOME:-$HOME/.cache}/b2l-recovery
ver=540.1.linux3
tarball="diskdev_cmds-$ver.tar.gz"
md5=0435afc389b919027b69616ad1b05709
sha256=b01b203a97f9a3bf36a027c13ddfc59292730552e62722d690d33bd5c24f5497
base=https://src.fedoraproject.org

for t in curl tar patch make file; do
  command -v "$t" >/dev/null || { echo "missing $t" >&2; exit 1; }
done

# 1. Zig (bundled musl libc + compiler-rt for aarch64-linux-musl)
if [[ -n "${ZIG:-}" ]]; then
  zig_cmd=("$ZIG")
elif command -v zig >/dev/null 2>&1; then
  zig_cmd=(zig)
else
  zvenv=${ZIG_VENV:-$cache/zigvenv}
  if [[ ! -x "$zvenv/bin/python" ]]; then
    command -v uv >/dev/null 2>&1 || { echo "install zig, or uv to fetch the ziglang wheel" >&2; exit 1; }
    mkdir -p "$cache"
    uv venv -q "$zvenv"
    VIRTUAL_ENV="$zvenv" uv pip install -q ziglang
  fi
  zig_cmd=("$zvenv/bin/python" -m ziglang)
fi
"${zig_cmd[@]}" version >/dev/null || { echo "Zig does not run: ${zig_cmd[*]}" >&2; exit 1; }

# 2. hfsprogs source
mkdir -p "$work" "$out"
cd "$work"
if [[ ! -f "$tarball" ]]; then
  curl -fL --retry 3 -o "$tarball" "$base/repo/pkgs/hfsplus-tools/$tarball/$md5/$tarball"
fi
echo "$sha256  $tarball" | sha256sum -c -
rm -rf "diskdev_cmds-$ver"
tar xf "$tarball"
cd "diskdev_cmds-$ver"

for p in hfsplus-tools-no-blocks.patch hfsplus-tools-learn-to-stdarg.patch hfsplus-tools-sysctl.patch; do
  [[ -f "$p" ]] || curl -fL --retry 3 -O "$base/rpms/hfsplus-tools/raw/rawhide/f/$p"
  patch -p1 -i "$p"
done

# 3. Linux fixes: HFSX HasFolderCount, SHA-1 without OpenSSL, uuid types without
# libuuid, and the glibc-isms musl does not provide.
python3 -I - "$PWD" <<'PY'
import os, sys
root = sys.argv[1]
p = os.path.join(root, 'newfs_hfs.tproj/makehfs.c')
s = open(p).read()
old = '''\t/* folder count is only supported on HFSX volumes */
#if !LINUX
\t// FIXME
\tif (dp->flags & kMakeCaseSensitive) {
\t\tcdp->flags \t\t= SWAP_BE16 (kHFSHasFolderCountMask);
\t}
#endif
'''
new = '''\t/* folder count is only supported on HFSX volumes */
\tif (dp->flags & kMakeCaseSensitive) {
\t\tcdp->flags \t\t= SWAP_BE16 (kHFSHasFolderCountMask);
\t}
'''
if old not in s:
    sys.exit('makehfs.c: expected Linux HasFolderCount block not found')
s = s.replace(old, new)
old = '#include <openssl/sha.h>'
new = '#include "sha1_compat.h"'
if old not in s:
    sys.exit('makehfs.c: expected openssl include not found')
open(p, 'w').write(s.replace(old, new, 1))

m = os.path.join(root, 'newfs_hfs.tproj/Makefile.lnx')
s = open(m).read()
s = s.replace('CFILES = hfs_endian.c makehfs.c newfs_hfs.c',
              'CFILES = hfs_endian.c makehfs.c newfs_hfs.c sha1_compat.c')
s = s.replace('-o newfs_hfs ${OFILES} -lcrypto', '-o newfs_hfs ${OFILES}')
open(m, 'w').write(s)

# musl has no libuuid; hfs_format.h only needs the uuid_t/uuid_string_t types.
os.makedirs(os.path.join(root, 'include/uuid'), exist_ok=True)
open(os.path.join(root, 'include/uuid/uuid.h'), 'w').write(r'''/* Minimal uuid types for hfsprogs on Linux without libuuid. */
#ifndef B2L_UUID_COMPAT_H
#define B2L_UUID_COMPAT_H
typedef unsigned char uuid_t[16];
#ifndef B2L_UUID_STRING_T
#define B2L_UUID_STRING_T
typedef char uuid_string_t[37];
#endif
#endif
''')
mh = os.path.join(root, 'include/missing.h')
s = open(mh).read()
old = 'typedef\tchar uuid_string_t[37];\n'
new = '''#ifndef B2L_UUID_STRING_T
#define B2L_UUID_STRING_T
typedef\tchar uuid_string_t[37];
#endif
'''
if old not in s:
    sys.exit('missing.h: uuid_string_t typedef not found')
open(mh, 'w').write(s.replace(old, new, 1))

open(os.path.join(root, 'include/b2l_compat.h'), 'w').write(r'''/* Minimal glibc-isms needed to build hfsprogs against musl. */
#ifndef B2L_COMPAT_H
#define B2L_COMPAT_H
#ifndef __P
#define __P(x) x
#endif
#ifndef __va_copy
#define __va_copy va_copy
#endif
#ifndef VERSION
#define VERSION "540.1.linux3"
#endif
typedef unsigned char u_char;
typedef unsigned short u_short;
typedef unsigned int u_int;
typedef unsigned long u_long;
#endif
''')

open(os.path.join(root, 'newfs_hfs.tproj/sha1_compat.h'), 'w').write(r'''/* Minimal SHA-1 for hfsprogs on Linux without OpenSSL. */
#ifndef B2L_SHA1_COMPAT_H
#define B2L_SHA1_COMPAT_H
#include <stdint.h>
#include <stddef.h>
#define SHA_DIGEST_LENGTH 20
typedef struct {
    uint32_t state[5];
    uint64_t count;
    uint8_t buffer[64];
} SHA_CTX;
void SHA1_Init(SHA_CTX *ctx);
void SHA1_Update(SHA_CTX *ctx, const void *data, size_t len);
void SHA1_Final(unsigned char digest[SHA_DIGEST_LENGTH], SHA_CTX *ctx);
#endif
''')
open(os.path.join(root, 'newfs_hfs.tproj/sha1_compat.c'), 'w').write(r'''#include "sha1_compat.h"
#include <string.h>

static uint32_t rol(uint32_t x, unsigned n) { return (x << n) | (x >> (32 - n)); }

static void transform(uint32_t state[5], const uint8_t block[64]) {
    uint32_t w[80], a, b, c, d, e, t;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
    for (i = 16; i < 80; i++)
        w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    a = state[0]; b = state[1]; c = state[2]; d = state[3]; e = state[4];
    for (i = 0; i < 80; i++) {
        if (i < 20) t = ((b & c) | ((~b) & d)) + 0x5A827999;
        else if (i < 40) t = (b ^ c ^ d) + 0x6ED9EBA1;
        else if (i < 60) t = ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC;
        else t = (b ^ c ^ d) + 0xCA62C1D6;
        t += rol(a, 5) + e + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d; state[4] += e;
}

void SHA1_Init(SHA_CTX *ctx) {
    ctx->state[0] = 0x67452301;
    ctx->state[1] = 0xEFCDAB89;
    ctx->state[2] = 0x98BADCFE;
    ctx->state[3] = 0x10325476;
    ctx->state[4] = 0xC3D2E1F0;
    ctx->count = 0;
}

void SHA1_Update(SHA_CTX *ctx, const void *data, size_t len) {
    const uint8_t *p = data;
    size_t have = (size_t)(ctx->count % 64);
    ctx->count += len;
    if (have) {
        size_t need = 64 - have;
        if (len < need) { memcpy(ctx->buffer + have, p, len); return; }
        memcpy(ctx->buffer + have, p, need);
        transform(ctx->state, ctx->buffer);
        p += need; len -= need;
    }
    while (len >= 64) { transform(ctx->state, p); p += 64; len -= 64; }
    if (len) memcpy(ctx->buffer, p, len);
}

void SHA1_Final(unsigned char digest[SHA_DIGEST_LENGTH], SHA_CTX *ctx) {
    uint64_t bits = ctx->count * 8;
    uint8_t pad = 0x80;
    uint8_t zero = 0;
    uint8_t lenbuf[8];
    int i;
    SHA1_Update(ctx, &pad, 1);
    while ((ctx->count % 64) != 56) SHA1_Update(ctx, &zero, 1);
    for (i = 0; i < 8; i++) lenbuf[7 - i] = (uint8_t)(bits >> (i * 8));
    SHA1_Update(ctx, lenbuf, 8);
    for (i = 0; i < 5; i++) {
        digest[i * 4] = (uint8_t)(ctx->state[i] >> 24);
        digest[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        digest[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        digest[i * 4 + 3] = (uint8_t)ctx->state[i];
    }
}
''')
PY

# 4. Cross-compile statically (no shared libraries in the recovery ramdisk).
cflags="-include $PWD/include/b2l_compat.h -I$PWD/include -DDEBUG_BUILD=0 -D_FILE_OFFSET_BITS=64 -D LINUX=1 -D BSD=1 -Os -ffunction-sections -fdata-sections"
ldflags="-static -s -Wl,--gc-sections"

make -f Makefile -j"$(nproc)" CC="${zig_cmd[*]} cc -target aarch64-linux-musl" \
  CFLAGS="$cflags" LDFLAGS="$ldflags"

install -m755 newfs_hfs.tproj/newfs_hfs "$out/mkfs.hfsplus"
install -m755 fsck_hfs.tproj/fsck_hfs "$out/fsck.hfsplus"

# 5. Build the tiny static device-mapper helper used by b2l-ios to map the
# exact HFS+ volume (SYSTEM has a 16 MiB log tail; USERDATA is larger than the
# 32 GiB root) before fsck/mount.
mkdir -p "$out"
"${zig_cmd[@]}" cc -target aarch64-linux-musl -static -Os -s -Wall -Wextra \
  "$repo/recovery/dm/b2l-dm.c" -o "$out/b2l-dm"
chmod 0755 "$out/b2l-dm"

# 6. Verify all are static aarch64 ELF binaries.
for b in mkfs.hfsplus fsck.hfsplus b2l-dm; do
  info=$(file -b "$out/$b")
  case "$info" in
    *"ELF 64-bit"*"ARM aarch64"*"statically linked"*) ;;
    *) echo "unexpected binary type for $out/$b: $info" >&2; exit 1 ;;
  esac
  echo "ok $out/$b: $(stat -c %s "$out/$b") bytes, $info"
done
echo "done. Copy $out into the device tree's recovery/root/sbin (recovery/install-to-devicetree.sh)."
