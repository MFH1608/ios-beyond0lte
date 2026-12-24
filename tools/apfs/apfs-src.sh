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
