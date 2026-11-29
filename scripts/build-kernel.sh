#!/bin/sh
# Build the Nook's kernel into os/out/uAltImg: the source of the "p3"
# kernel update CyanogenMod 10.2.1 runs on (steven676's
# ti-omap-encore-kernel3, commit bf1603b), with p3's own config
# (os/kernel/p3.config, taken from inside p3's image), MyNook's
# changes to it (os/kernel/mynook.config) and MyNook's patches
# (os/kernel/patches/*.patch, applied in name order). The steps are
# in os/kernel/build.sh.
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

if [ ! -f "$ROOT/vendor/ti-omap-encore-kernel3-bf1603b.tar.gz" ]; then
	echo "Fetch the kernel source first: scripts/fetch.sh kernel" >&2
	exit 1
fi
mkdir -p "$OUT"

# (No --platform: the image is x86-64 already, and naming it makes
# Docker look for the image online instead.)
docker run --rm \
	-v mynook-kernel:/k -v "$ROOT:/src:ro" -v "$OUT:/out" \
	mynook-kernel sh /src/os/kernel/build.sh
ls -l "$OUT/uAltImg"
