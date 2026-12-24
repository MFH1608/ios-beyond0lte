#!/bin/bash
# Build apfs-wtest (tests of the APFS write path) from the kernel's own files: tools/apfs/build-wtest.sh [OUT]
set -eu
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
OUT=${1:-$ROOT/build/apfs/apfs-wtest}
# shellcheck source=tools/apfs/apfs-src.sh
. "$HERE/apfs-src.sh"
SRC=""
for d in ${APFS_SRC:-} "$ROOT/fs/apfs" "$ROOT/xnu/bsd/miscfs/apfs" "$ROOT/../kernel/overlay/bsd/miscfs/apfs"; do
	[ -f "$d/apfs_node.c" ] && { SRC=$d; break; }
done
[ -n "$SRC" ] || { echo "build-wtest.sh: no apfs_node.c (APFS_SRC=fs/apfs or an assembled kernel tree)" >&2; exit 1; }
mkdir -p "$(dirname "$OUT")"
OBJ=$(mktemp -d)
trap 'rm -rf "$OBJ"' EXIT
cc -std=c11 -O2 -w -I"$HERE/host-shim" -c -o "$OBJ/apfs_deflate.o" "$SRC/apfs_deflate.c"
apfs_openssl_flags
cc -std=c11 -D_DEFAULT_SOURCE -O2 -g -Wall -Wextra -Wno-unused-parameter -I"$SRC" -I"$HERE" ${TOOL_CFLAGS:-} $OPENSSL_CFLAGS -o "$OUT" \
	"$HERE/apfs-wtest.c" "$SRC/apfs_node.c" "$SRC/apfs_w.c" "$SRC/apfs_bt.c" "$SRC/apfs_fsw.c" "$SRC/apfs_lib.c" "$SRC/apfs_zbitmap.c" "$OBJ/apfs_deflate.o" -lz $OPENSSL_LIBS -pthread
echo "build-wtest.sh: $OUT (from $SRC)"
