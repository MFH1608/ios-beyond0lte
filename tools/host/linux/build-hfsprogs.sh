#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Build mkfs.hfsplus and fsck.hfsplus from Apple's diskdev_cmds (hfsprogs) on
# Linux. The Fedora/AUR source disables the HFSX HasFolderCount flag on Linux
# (#if !LINUX), so a case-sensitive mkfs.hfsplus -s volume fails fsck and the
# B2L root builder stops. This applies the Fedora patches and enables the flag,
# then installs into PREFIX/bin (default ~/.local/bin).
#
#   build-hfsprogs.sh
#   PREFIX=/usr/local sudo -E tools/host/linux/build-hfsprogs.sh
#
# Needs: curl, tar, patch, make, cc, libbsd headers (Arch: libbsd; Debian:
# libbsd-dev). No macOS tools.
set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
prefix=${PREFIX:-$HOME/.local}
work=${WORK:-$repo/out/host/hfsprogs}
ver=540.1.linux3
tarball="diskdev_cmds-$ver.tar.gz"
sha256=b01b203a97f9a3bf36a027c13ddfc59292730552e62722d690d33bd5c24f5497
md5=0435afc389b919027b69616ad1b05709
base=https://src.fedoraproject.org

for t in curl tar patch make cc; do
  command -v "$t" >/dev/null || { echo "missing $t" >&2; exit 1; }
done
mkdir -p "$work" "$prefix/bin"
cd "$work"
if [[ ! -f "$tarball" ]]; then
  curl -fsSL --retry 3 -o "$tarball" \
    "$base/repo/pkgs/hfsplus-tools/$tarball/$md5/$tarball"
fi
echo "$sha256  $tarball" | sha256sum -c -
rm -rf "diskdev_cmds-$ver"
tar xf "$tarball"
cd "diskdev_cmds-$ver"

for p in hfsplus-tools-no-blocks.patch hfsplus-tools-learn-to-stdarg.patch hfsplus-tools-sysctl.patch; do
  [[ -f "$p" ]] || curl -fsSL --retry 3 -O "$base/rpms/hfsplus-tools/raw/rawhide/f/$p"
  patch -p1 -i "$p"
done

# The Linux FIXME skips kHFSHasFolderCountMask on HFSX; fsck_hfs then reports
# "HasFolderCount flag needs to be set" and exits 8. Enable it like macOS.
python3 -I - newfs_hfs.tproj/makehfs.c <<'PY'
import sys
p = sys.argv[1]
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
open(p, 'w').write(s.replace(old, new))
PY

make -f Makefile -j"$(nproc)"
install -m755 newfs_hfs.tproj/newfs_hfs "$prefix/bin/mkfs.hfsplus"
install -m755 fsck_hfs.tproj/fsck_hfs "$prefix/bin/fsck.hfsplus"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/b2l-hfsprogs.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
truncate -s 256M "$tmp/test.hfs"
"$prefix/bin/mkfs.hfsplus" -s -J -v B2LCHECK "$tmp/test.hfs" >/dev/null
"$prefix/bin/fsck.hfsplus" -f -n "$tmp/test.hfs" >/dev/null
echo "installed $(command -v "$prefix/bin/mkfs.hfsplus") and fsck.hfsplus; HFSX self-test passed"