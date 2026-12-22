#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause
# Build the LineageOS exynos9820 kernel for beyond0lte with HFS+/HFSX built in,
# so the OrangeFox/TWRP recovery can mount and fsck the B2L iOS volumes.
#
#   KERNEL_SRC=/path/to/android_kernel_samsung_exynos9820 recovery/kernel/build-image.sh
#   AOSP_CLANG=/path/to/prebuilts/clang/host/linux-x86/clang-r563880/bin \
#     KERNEL_SRC=... recovery/kernel/build-image.sh
#
# Defaults:
#   KERNEL_SRC  out/kernel-src (tarball from the pinned LineageOS commit is
#               downloaded into out/kernel-src.tar.gz when KERNEL_SRC is unset)
#   OUT         out/recovery/kernel
#   CC tools    system clang/ld.lld/llvm-*, or $AOSP_CLANG/{clang,ld.lld,...}
#
# Result: out/recovery/Image (copy to the device tree's prebuilt/Image).
set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
kernel_repo=${KERNEL_REPO:-LineageOS/android_kernel_samsung_exynos9820}
commit=${KERNEL_COMMIT:-a412cfaf86b980ce35cae96a35f678c8ea551575}
defconfig=${KERNEL_DEFCONFIG:-exynos9820-beyond0lte_defconfig}
work=${KERNEL_WORK_NAME:-kernel}
fragment="$repo/recovery/kernel/hfsplus.fragment"
out=${OUT:-$repo/out/recovery/kernel}
image_out=${IMAGE_OUT:-$repo/out/recovery/Image}
# GNU make >= 4.4 exports recursive variables to $(shell ...) too, which makes
# this 4.14 kernel's parse phase exponential (GNU make bug #64746). Use make 4.3
# via MAKE_BIN=/path/to/make-4.3 if the system make is 4.4 or newer.
make_bin=${MAKE_BIN:-make}
"$make_bin" --version >/dev/null 2>&1 || { echo "make not found: $make_bin" >&2; exit 1; }
make_ver=$("$make_bin" --version | sed -n '1s/.* \([0-9][0-9.]*\).*/\1/p')
case "$make_ver" in
  4.[4-9]*|[5-9]*)
    if [[ -z "${MAKE_BIN:-}" ]]; then
      for cand in "$repo/out/host/make-4.3/bin/make" \
                  "$HOME/.local/make-4.3/bin/make" \
                  "$HOME/.local/bin/make-4.3"; do
        if [[ -x "$cand" ]] && "$cand" --version | grep -q 'GNU Make 4\.3'; then
          make_bin=$cand
          echo "== make 4.4+ found; using $make_bin for this 4.14 kernel"
          break
        fi
      done
    fi
    case "$("$make_bin" --version | sed -n '1s/.* \([0-9][0-9.]*\).*/\1/p')" in
      4.[4-9]*|[5-9]*)
        echo "error: GNU make $make_ver is too new for this 4.14 kernel." >&2
        echo "       Make >= 4.4 expands exported recursive variables in \$(shell ...)" >&2
        echo "       (GNU make bug #64746) and the build hangs during parsing." >&2
        echo "       Build GNU make 4.3 and pass MAKE_BIN=/path/to/make-4.3" >&2
        echo "       (see docs/recovery.md) or install it at ~/.local/make-4.3/bin/make." >&2
        exit 1
        ;;
    esac
    ;;
esac

if [[ -n "${AOSP_CLANG:-}" ]]; then
  tc=$AOSP_CLANG
  cc=$tc/clang
  ld=$tc/ld.lld
  ar=$tc/llvm-ar
  nm=$tc/llvm-nm
  objcopy=$tc/llvm-objcopy
  objdump=$tc/llvm-objdump
  strip=$tc/llvm-strip
  for t in "$cc" "$ld" "$ar" "$nm" "$objcopy" "$objdump" "$strip"; do
    [[ -x "$t" ]] || { echo "missing $t (bad AOSP_CLANG?)" >&2; exit 1; }
  done
else
  cc=clang; ld=ld.lld; ar=llvm-ar; nm=llvm-nm
  objcopy=llvm-objcopy; objdump=llvm-objdump; strip=llvm-strip
  for t in "$cc" "$ld" "$ar" "$nm" "$objcopy" "$objdump" "$strip"; do
    command -v "$t" >/dev/null || { echo "missing $t (set AOSP_CLANG=.../bin)" >&2; exit 1; }
  done
fi

if [[ -z "${KERNEL_SRC:-}" ]]; then
  src_dir="$repo/out/$work-src"
  tarball="$src_dir.tar.gz"
  if [[ ! -d "$src_dir" ]]; then
    mkdir -p "$repo/out"
    if [[ ! -f "$tarball" ]]; then
      echo "== downloading kernel source $kernel_repo@$commit"
      curl -fL -C - --retry 10 --retry-delay 3 -o "$tarball" \
        "https://codeload.github.com/$kernel_repo/tar.gz/$commit"
    fi
    mkdir -p "$src_dir"
    tar xzf "$tarball" -C "$src_dir" --strip-components=1
  fi
  KERNEL_SRC=$src_dir
fi
[[ -f "$KERNEL_SRC/Makefile" ]] || { echo "not a kernel tree: $KERNEL_SRC" >&2; exit 1; }
[[ -f "$KERNEL_SRC/arch/arm64/configs/$defconfig" ]] || { echo "missing $defconfig" >&2; exit 1; }

mkdir -p "$out"
# Newer clang releases add warnings (e.g. clang 23's -Wunused-but-set-global)
# that this 4.14 vendor tree treats as errors under -Werror. Disable only the
# warnings the selected compiler actually knows about.
extra_kcflags=${KCFLAGS:-}
make_opts=(-C "$KERNEL_SRC" O="$out" ARCH=arm64
  CC="$cc" LD="$ld" AR="$ar" NM="$nm"
  OBJCOPY="$objcopy" OBJDUMP="$objdump" STRIP="$strip")
if echo 'int b2l_warning_probe;' | "$cc" -Wno-unused-but-set-global -Werror \
     -Werror=unknown-warning-option -x c -c -o /dev/null - >/dev/null 2>&1; then
  extra_kcflags="${extra_kcflags:+$extra_kcflags }-Wno-unused-but-set-global"
  # bcmdhd appends "-Wall -Werror" to ccflags-y, after KBUILD_CFLAGS/KCFLAGS,
  # so a -Wno flag there would be re-enabled. Drop -Werror for the one file
  # that trips clang 23's -Wunused-but-set-global instead.
  make_opts+=(CFLAGS_REMOVE_dhd_debug.o=-Werror)
fi
if [[ -n "$extra_kcflags" ]]; then
  make_opts+=(KCFLAGS="$extra_kcflags")
  echo "== extra KCFLAGS: $extra_kcflags"
fi

echo "== configure $defconfig + HFS+"
"$make_bin" "${make_opts[@]}" -s "$defconfig" </dev/null
cat "$fragment" >> "$out/.config"
"$make_bin" "${make_opts[@]}" -s olddefconfig </dev/null
grep -qx 'CONFIG_HFSPLUS_FS=y' "$out/.config" || {
  echo "CONFIG_HFSPLUS_FS=y did not survive olddefconfig; check $fragment" >&2
  exit 1
}
grep -qx 'CONFIG_NLS_UTF8=y' "$out/.config" || {
  echo "CONFIG_NLS_UTF8=y missing; HFS+ needs it" >&2
  exit 1
}

echo "== build Image with $(nproc) jobs"
# </dev/null: kconfig's silentoldconfig can block on stdin when stdin is an
# open pipe (CI, background jobs), instead of taking the defaults.
"$make_bin" "${make_opts[@]}" -j"$(nproc)" Image </dev/null

if [[ ! -f "$out/fs/hfsplus/built-in.o" && ! -f "$out/fs/hfsplus/built-in.a" ]]; then
  echo "fs/hfsplus/built-in.o was not built (HFS+ is not built-in)" >&2
  exit 1
fi
grep -q 'hfsplus_fill_super' "$out/System.map" || {
  echo "System.map has no hfsplus_fill_super" >&2
  exit 1
}
[[ -f "$out/arch/arm64/boot/Image" ]] || { echo "missing boot Image" >&2; exit 1; }

mkdir -p "$(dirname "$image_out")"
cp -f "$out/arch/arm64/boot/Image" "$image_out"
size=$(stat -c %s "$image_out")
sha=$(sha256sum "$image_out" | cut -d' ' -f1)
echo "built $image_out ($size bytes)"
echo "sha256 $sha"
echo "next: recovery/install-to-devicetree.sh /path/to/device/samsung/beyond0lte --kernel $image_out"
