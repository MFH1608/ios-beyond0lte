#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Static checks for the b2l-ios device-mapper integration and b2l-dm helper.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ios="$root/recovery/root/sbin/b2l-ios"
dm="$root/recovery/dm/b2l-dm.c"

sh -n "$ios"

# fsck/mount must operate on the dm mapping, not the raw partition.
grep -q 'create-hfs "\$cd_dmname" "\$cd_dev" "\$cd_node" "\$cd_mode"' "$ios"
grep -q '"\$FSCK" -f -n "\$cf_node"' "$ios"
grep -q '"\$FSCK" -f -n "\$cm_node"' "$ios"
grep -q 'mount -t hfsplus -o ro "\$cm_node" "\$cm_mnt"' "$ios"
grep -q 'mount -t hfsplus -o rw "\$cm_node" "\$cm_mnt"' "$ios"
grep -q 'remove_dm "\$cu_name" "\$cu_dmname" "\$cu_node"' "$ios"

# The hfsplus mount parser rejects generic options such as nosuid/nodev/atime.
if grep -q 'mount -t hfsplus -o [a-z,]*\(nosuid\|nodev\|noatime\)' "$ios"; then
  echo 'b2l-ios passes unsupported options to hfsplus' >&2
  exit 1
fi

# The helper must request DM ioctl 4.37 (kernel 4.14) and map the exact HFS
# volume from blockSize * totalBlocks, never the whole partition.
grep -q 'd->version\[1\] = 37;' "$dm"
grep -q 'uint64_t volume_bytes = (uint64_t)bs \* (uint64_t)blocks;' "$dm"
grep -q 'volume_bytes > dev_bytes' "$dm"
grep -q 'DM_READONLY_FLAG' "$dm"
grep -q 'create-hfs NAME DEVICE NODE \[ro|rw\]' "$dm"

# b2l-dm must compile warning-free as C on the host (it is cross-built for the
# ramdisk by build-recovery-tools.sh).
cc -std=gnu11 -Wall -Wextra -Werror -fsyntax-only "$dm"

echo 'b2l-ios dm OK'
