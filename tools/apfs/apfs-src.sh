# Where the kernel's APFS code is, for the tools that build it as a program here: sourced, it sets
# APFS_SRC. The repository keeps the sources at fs/apfs (mapped to bsd/miscfs/apfs in the xnu
# tree); an assembled tree under xnu/ or the old HakiOS layout are fallbacks.
# shellcheck shell=bash
apfs_src_find() {
	local root=$1 d
	for d in "$root/fs/apfs" "$root/xnu/bsd/miscfs/apfs" \
		"$root/../fs/apfs" "$root/xnu-src/xnu-8796.121.2/bsd/miscfs/apfs" \
		"$root/xnu/files/bsd/miscfs/apfs"; do
		if [ -f "$d/apfs_lib.c" ]; then
			(cd "$d" && pwd)
			return 0
		fi
	done
	echo "apfs-src.sh: apfs_lib.c is not in fs/apfs or an assembled xnu tree" >&2
	return 1
}

# Set OPENSSL_CFLAGS and OPENSSL_LIBS for host tools that include <openssl/sha.h>.
# On macOS, Homebrew's openssl@3 is keg-only, so its include/lib directories are not on
# the compiler's default search path.
apfs_openssl_flags() {
	OPENSSL_CFLAGS=""
	OPENSSL_LIBS="-lcrypto"
	if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists libcrypto 2>/dev/null; then
		OPENSSL_CFLAGS=$(pkg-config --cflags libcrypto)
		OPENSSL_LIBS=$(pkg-config --libs libcrypto)
	elif command -v brew >/dev/null 2>&1; then
		for formula in openssl@3 openssl; do
			prefix=$(brew --prefix "$formula" 2>/dev/null) || continue
			if [ -f "$prefix/include/openssl/sha.h" ]; then
				OPENSSL_CFLAGS="-I$prefix/include"
				OPENSSL_LIBS="-L$prefix/lib -lcrypto"
				break
			fi
		done
	fi
}
