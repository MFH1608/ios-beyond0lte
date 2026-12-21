#!/bin/bash
# flash-boot.sh IMAGE SHA256 -- guarded BOOT write + readback (all adb calls with </dev/null)
# Default target: Galaxy S10e SM-G970F (beyond0lte), BOOT /dev/block/sda14 57,671,680 bytes.
set -e
adb="${ADB:-adb} -s ${B2L_SERIAL:?set B2L_SERIAL (config/local.env.example)}"
img=$1; want=$2
size=$(stat -f %z "$img" 2>/dev/null || stat -c %s "$img")
model="${B2L_MODEL:-SM-G970F}"; block="${B2L_BOOT_BLOCK:-/dev/block/sda14}"; part_bytes="${B2L_BOOT_BYTES:-57671680}"
[ "$($adb get-state 2>/dev/null </dev/null)" = recovery ] || { echo not-in-twrp; exit 1; }
if command -v shasum >/dev/null 2>&1; then host_hash=$(shasum -a 256 "$img" | cut -d' ' -f1); else host_hash=$(sha256sum "$img" | cut -d' ' -f1); fi
[ "$host_hash" = "$want" ] || { echo host-hash-bad; exit 1; }
$adb shell "[ \"\$(id -u)\" = 0 ] && [ \"\$(getprop ro.boot.em.model)\" = $model ] && [ \"\$(readlink -f /dev/block/by-name/boot)\" = $block ] && [ \"\$(blockdev --getsize64 $block)\" = $part_bytes ] && ! grep -q '^$block ' /proc/mounts && echo GUARD_OK" </dev/null | grep -q GUARD_OK || { echo guard-failed; exit 1; }
echo guards ok; $adb push "$img" /tmp/b1l-boot.img </dev/null
[ "$($adb shell sha256sum /tmp/b1l-boot.img </dev/null | cut -c1-64)" = $want ] || { echo push-bad; exit 1; }
$adb shell "dd if=/tmp/b1l-boot.img of=$block bs=4096 conv=fsync && sync && rm -f /tmp/b1l-boot.img" </dev/null
got=$($adb shell "echo 3 > /proc/sys/vm/drop_caches; head -c $size $block | sha256sum" </dev/null | cut -c1-64)
echo "boot readback $got"; [ "$got" = $want ] && echo BOOT-OK
