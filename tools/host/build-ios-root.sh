#!/bin/bash
# Build the 32 GiB case-sensitive Journaled HFS+ iOS 26 root for the S10 port,
# following docs/ios-userspace-root.md. Run with sudo:
#
#   sudo bash tools/host/build-ios-root.sh
#
# Reads the decrypted 23G90 images in $S10_PORT/ipsw-23G90 (decrypting from
# ~/Downloads/iPhone17,2_26.6.2_23G90_Restore.ipsw when needed) and writes
# out/ipsw/ios26-userdata.hfs.img in this repository. Touches no phone.
set -euo pipefail
[[ $EUID -eq 0 ]] || { echo "run with sudo" >&2; exit 1; }
user_home=$(eval echo "~${SUDO_USER:-$USER}")
port="${S10_PORT:-$user_home/Developer/s10-port}"
ipsw="$port/ipsw-23G90"
repo="${B2L_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)}"
tools="$repo/tools/host"
python="${PY_ENV:-}"
if [[ -z "$python" ]]; then
  if [[ -x "$user_home/Developer/tools/mamba/envs/s10/bin/python3" ]]; then
    python="$user_home/Developer/tools/mamba/envs/s10/bin/python3"
  else
    python=python3
  fi
fi
out="$repo/out/ipsw"
image="$out/ios26-userdata.hfs.img"
log="$out/build-ios-root.log"

mkdir -p "$out" "$repo/out/bin"
# B1L-0250: an earlier image is kept, renamed with its date (nothing is deleted).
if [[ -e "$image" ]]; then
  old="$image.before-$(date -r "$image" +%Y%m%d-%H%M)"
  [[ ! -e "$old" ]] || { echo "$old already exists; move it away first" >&2; exit 1; }
  mv "$image" "$old"
  [[ ! -e "$image.sha256" ]] || mv "$image.sha256" "$old.sha256"
  echo "earlier image kept as $old"
fi
exec > >(tee "$log") 2>&1

echo "== 0/7 decrypted IPSW images"
if [[ ! -f "$ipsw/OS.dmg" || ! -f "$ipsw/SystemOS.dmg" || ! -f "$ipsw/AppOS.dmg" ]]; then
  src="${IPSW:-$user_home/Downloads/iPhone17,2_26.6.2_23G90_Restore.ipsw}"
  [[ -f "$src" ]] || { echo "missing $src (set IPSW=...)" >&2; exit 1; }
  mkdir -p "$ipsw"
  unzip -o -q "$src" 094-95611-090.dmg.aea 094-96846-092.dmg.aea 094-96441-094.dmg -d "$ipsw"
  for pair in "094-95611-090:OS" "094-96846-092:SystemOS"; do
    name=${pair%%:*}; dst=${pair##*:}
    head -c 65536 "$ipsw/$name.dmg.aea" > "$ipsw/$name.head"
    key=$("$python" -I "$tools/aea-key.py" "$ipsw/$name.head")
    aea decrypt -i "$ipsw/$name.dmg.aea" -o "$ipsw/$dst.dmg" -key-value "$key"
    rm -f "$ipsw/$name.head"
  done
  mv "$ipsw/094-96441-094.dmg" "$ipsw/AppOS.dmg"
  chown -R "${SUDO_USER:-root}" "$ipsw"
fi
ls -la "$ipsw"/OS.dmg "$ipsw"/SystemOS.dmg "$ipsw"/AppOS.dmg

attached=()
cleanup() {
  # Clean unmount first so the HFS journal is closed; force only as a fallback.
  for m in "${attached[@]:-}"; do
    [[ -n "$m" ]] || continue
    hdiutil detach "$m" >/dev/null 2>&1 || hdiutil detach -force "$m" >/dev/null 2>&1 || true
  done
}
trap cleanup EXIT

# attach IMAGE [options...] -> prints the mount point. Runs in $(...), so the
# caller records the mount point for cleanup.
attach() {
  local mnt
  mnt=$(hdiutil attach -plist -nobrowse -owners on "$@" |
    grep -A1 '<key>mount-point</key>' | grep -o '<string>.*</string>' | sed 's/<[^>]*>//g' | head -1)
  [[ -n "$mnt" ]] || { echo "attach failed: $*" >&2; exit 1; }
  echo "$mnt"
}

echo "== 1/7 create raw 32 GiB case-sensitive Journaled HFS+"
hdiutil create -size 32g -layout NONE -fs "Case-sensitive Journaled HFS+" \
  -volname B2LIOSROOT -type UDTO -o "$out/ios26-userdata.hfs"
mv "$out/ios26-userdata.hfs.cdr" "$image"
chown "${SUDO_USER:-root}" "$image"

echo "== 2/7 attach images"
root=$(attach -readwrite -imagekey diskimage-class=CRawDiskImage "$image"); attached+=("$root")
os=$(attach -readonly "$ipsw/OS.dmg"); attached+=("$os")
sysos=$(attach -readonly "$ipsw/SystemOS.dmg"); attached+=("$sysos")
appos=$(attach -readonly "$ipsw/AppOS.dmg"); attached+=("$appos")
echo "root=$root os=$os systemos=$sysos appos=$appos"
mdutil -i off "$root" >/dev/null 2>&1 || true   # no Spotlight index written into the iOS root
[[ -x "$os/sbin/launchd" && -d "$sysos/System/Library/Caches/com.apple.dyld" ]] || {
  echo "unexpected source layout" >&2; exit 1; }

echo "== 3/7 copy OS"
"$python" -I "$tools/copy-tree.py" "$os" "$root" --report "$out/copy-os.json"
echo "== 4/7 copy cryptexes"
mkdir -p "$root/private/preboot/Cryptexes"
"$python" -I "$tools/copy-tree.py" "$sysos" "$root/private/preboot/Cryptexes/OS" --report "$out/copy-systemos.json"
"$python" -I "$tools/copy-tree.py" "$appos" "$root/private/preboot/Cryptexes/App" --report "$out/copy-appos.json"

echo "== 5/7 prepare-ios-root.py (dry run, apply, verify)"
"$python" -I "$repo/scripts/prepare-ios-root.py" "$root" --dry-run
"$python" -I "$repo/scripts/prepare-ios-root.py" "$root" --report "$out/prepare-report.json"
"$python" -I "$repo/scripts/prepare-ios-root.py" "$root" --verify

echo "== 5b/7 PAC translation (B1L-0011/0012/0250)"
orig="$repo/out/static-work/orig"; tr="$repo/out/static-work/out"
nc="$repo/out/bin/nc-static"
rel=private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld
cc -std=c11 -O2 -D_GNU_SOURCE -I"$repo/kernel/cache" -I"$repo/kernel/overlay/bsd/kern" \
  "$repo/tools/host/static-translate/nc-static.c" "$repo/kernel/cache/b2l_cache_core.c" \
  "$repo/kernel/cache/CacheSha.c" -o "$nc"
rm -rf "$tr"; mkdir -p "$orig" "$tr"
names=()
for f in "$sysos/System/Library/Caches/com.apple.dyld"/dyld_shared_cache_arm64e*; do
  [[ -f "$f" ]] || continue
  base=$(basename "$f")
  case "$base" in *.atlas|*.symbols) continue;; esac
  cmp -s "$f" "$orig/$base" 2>/dev/null || cp "$f" "$orig/$base"
  names+=("$base")
done
[[ ${#names[@]} -eq 84 ]] || { echo "expected 84 cache files, found ${#names[@]}" >&2; exit 1; }
main_first=("$orig/dyld_shared_cache_arm64e")
for name in "${names[@]}"; do
  [[ "$name" == dyld_shared_cache_arm64e ]] || main_first+=("$orig/$name")
done
"$nc" apply "$tr" "${main_first[@]}"
tr_files=()
for f in "${main_first[@]}"; do tr_files+=("$tr/$(basename "$f")"); done
# MediaServices objc_release on an error path (B1L-0011): exact targets checked by nop-call.
"$nc" nop-call "${tr_files[@]}" -- 0x1ae8593f8 0x1b2571fe0
"$nc" nop-call "${tr_files[@]}" -- 0x1ae85d7f0 0x1b2571ff0
for name in "${names[@]}"; do
  "$nc" compare "$orig/$name" "$tr/$name" > "$out/compare-$name.txt" 2>&1 || {
    echo "compare reported differences for $name (see $out/compare-$name.txt)"; }
done
n=0
for name in "${names[@]}"; do
  dst="$root/$rel/$name"
  [[ -f "$dst" ]] || { echo "missing target $name" >&2; exit 1; }
  cmp -s "$orig/$name" "$dst" || { echo "$name in the image is not the original cache" >&2; exit 1; }
  meta=$(stat -f '%u:%g %Lp %i' "$dst")
  dd if="$tr/$name" of="$dst" bs=4m conv=notrunc 2>/dev/null
  cmp -s "$tr/$name" "$dst" || { echo "verify failed: $name" >&2; exit 1; }
  [[ $(stat -f '%u:%g %Lp %i' "$dst") == "$meta" ]] || { echo "metadata changed: $name" >&2; exit 1; }
  n=$((n + 1))
done
echo "cache files translated: $n"
echo "standalone arm64e Mach-O files (outside the cache and /private/var, plus the staged apps the kernel moves to"
echo "/Applications, B1L-0018/0024), in place"
macho_files() {
  find "$root" -xdev -type f -size +8k ! -path '*/com.apple.dyld/*' ! -path "$root/private/var/*" -print0
  [[ ! -d "$root/private/var/staged_system_apps" ]] || find "$root/private/var/staged_system_apps" -xdev -type f -size +8k -print0
}
macho_files | xargs -0 "$nc" macho-apply | awk '/^macho-apply|^MACHO|^  /' | sort | uniq -c | sort -rn | head -20
echo "check: no convertible words left"
macho_files | xargs -0 "$nc" macho 2>/dev/null | grep -E 'MACHO TOTAL' | sort | uniq -c

echo "== 6/7 unmount and fsck"
sync
cleanup; attached=()
dev=$(hdiutil attach -nomount -imagekey diskimage-class=CRawDiskImage "$image" | awk 'NR==1{print $1}')
attached+=("$dev")
fsck_hfs -fn "$dev"
cleanup; attached=()

echo "== 7/7 hash"
shasum -a 256 "$image" | tee "$out/ios26-userdata.hfs.img.sha256"
echo "done: $image"
