#!/bin/bash
# Build uboot.img for HCT PX6 / RK3399 head units.
#
#   extended-px6/build.sh <defconfig>                build the committed tree (HEAD), e.g. rk3399-extended-px6_defconfig
#   extended-px6/build.sh --vendor [vendor.bin]      build tag hct-px6-2023.05.30 with the vendor settings and,
#                                              if a vendor u-boot.bin (body of uboot.img) is given, compare
#
# Needs CROSS_COMPILE pointing to Linaro GCC 6.3.1 2017.05 (aarch64-linux-gnu-) for byte-identical results.
# Builds in a temporary copy of the committed tree (in-tree like the vendor, no .git => no -g<hash> suffix);
# uncommitted changes are NOT included.
# SOURCE_DATE_EPOCH: default = commit time of HEAD; the release notes list the value of each release image.
# Output: $OUT (default ./out): u-boot.bin, uboot.img, SHA256SUMS.
set -euo pipefail
TOP=$(git rev-parse --show-toplevel)
: "${CROSS_COMPILE:?set CROSS_COMPILE, e.g. .../gcc-linaro-6.3.1-2017.05-x86_64_aarch64-linux-gnu/bin/aarch64-linux-gnu-}"
export ARCH=arm SOURCE_DATE_TZ=${SOURCE_DATE_TZ:-Asia/Shanghai}
OUT=${OUT:-$PWD/out}
VENDOR_BIN=""
if [ "${1:-}" = --vendor ]; then
	REF=hct-px6-2023.05.30; CFG=rk3399-hct_defconfig; export SOURCE_DATE_EPOCH=1685434279; VENDOR_BIN=${2:-}
else
	REF=HEAD; CFG=${1:?defconfig missing}
	export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(git -C "$TOP" log -1 --format=%ct HEAD)}
fi
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
git -C "$TOP" archive "$REF" | tar x -C "$W"
cd "$W"
make "$CFG" >/dev/null 2>&1
# host tools of this old tree need these flags with current host compilers
make -j"$(nproc)" HOSTCFLAGS="-O2 -fcommon -Wno-error -include stdint.h" > build.log 2>&1 || { tail -30 build.log; exit 1; }
./tools/loaderimage --pack --uboot u-boot.bin uboot.img 0x200000 --size 2048 2 >/dev/null
mkdir -p "$OUT"; cp u-boot.bin uboot.img "$OUT/"
(cd "$OUT" && sha256sum u-boot.bin uboot.img > SHA256SUMS && cat SHA256SUMS)
strings -n6 u-boot.bin | grep -m1 "^U-Boot 2017"
if [ -n "$VENDOR_BIN" ]; then
	cmp u-boot.bin "$VENDOR_BIN" && echo BYTE-IDENTICAL || { echo "differs: $(cmp -l u-boot.bin "$VENDOR_BIN" | wc -l) bytes"; exit 1; }
fi
