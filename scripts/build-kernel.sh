#!/bin/sh
# Build the Nook's kernel into os/out/uAltImg: the source of the "p3"
# kernel update CyanogenMod 10.2.1 runs on (steven676's
# ti-omap-encore-kernel3, commit bf1603b), with p3's own config
# (os/kernel/p3.config, taken from inside p3's image) and MyNook's
# patches (os/kernel/patches/*.patch, applied in name order).
#
#   scripts/build-kernel.sh
#
# Needs the source (scripts/fetch.sh kernel) and the build box
# (docker build -t mynook-kernel os/kernel). The source is unpacked in
# a Docker volume, not on the Mac: Linux has files whose names differ
# only in capitals, which the Mac's disk can't keep apart.
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/os/out"
SRC=ti-omap-encore-kernel3-bf1603b

if [ ! -f "$ROOT/vendor/$SRC.tar.gz" ]; then
	echo "Fetch the kernel source first: scripts/fetch.sh kernel" >&2
	exit 1
fi
mkdir -p "$OUT"

# A fresh tree each time, so a patch taken out of os/kernel/patches
# doesn't linger. "-mynook" marks the build in /proc/version, and the
# builder's name there is a fixed one, not this Mac's.
# (No --platform: the image is x86-64 already, and naming it makes
# Docker look for the image online instead.)
docker run --rm \
	-v mynook-kernel:/k -v "$ROOT:/src:ro" -v "$OUT:/out" \
	mynook-kernel sh -c "
	set -e
	cd /k
	rm -rf linux
	mkdir linux
	tar -C linux --strip-components=1 -xzf /src/vendor/$SRC.tar.gz
	cd linux
	for p in /src/os/kernel/patches/*.patch; do
		[ -e \"\$p\" ] || continue
		echo \"Patch: \$(basename \"\$p\")\"
		patch -p1 --quiet < \"\$p\"
	done
	sed 's/^CONFIG_LOCALVERSION=.*/CONFIG_LOCALVERSION=\"-mynook\"/' \
		/src/os/kernel/p3.config > .config
	M='ARCH=arm CROSS_COMPILE=arm-linux-gnueabi-'
	make \$M oldnoconfig >/dev/null
	echo 'Config, against p3:'
	diff /src/os/kernel/p3.config .config | grep '^[<>] CONFIG' || true
	make \$M -j\$(nproc) uImage LOADADDR=0x80008000 \
		KBUILD_BUILD_USER=mynook KBUILD_BUILD_HOST=build >/dev/null
	cp arch/arm/boot/uImage /out/uAltImg
	"
ls -l "$OUT/uAltImg"
