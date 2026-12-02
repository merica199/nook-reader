#!/bin/sh
# Update MyNook over its USB drive: no adb, no CyanogenMod.
#
#   scripts/nook-update.sh            the system (os/out/uAltRam)
#   scripts/nook-update.sh --kernel   the system and the kernel
#                                     (os/out/uAltImg)
#   scripts/nook-update.sh --kernel-only
#
# On the Nook, under MyNook: plug into the Mac and tap "Share books".
# This copies each image (from scripts/build-os.sh and
# scripts/build-kernel.sh) and its SHA-256 into MyNook-update/ on the
# drive, then ejects it. MyNook takes the drive back, checks the
# files, installs them and restarts (reader/platform_fb.c, fb_update).
# Sending the kernel needs MyNook 0.2.24 or later on the Nook; older
# ones install only the system and leave uAltImg on the drive.
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/os/out"
VOLUME=/Volumes/MyNOOKcolor

case "$1" in
"")		FILES=uAltRam ;;
--kernel)	FILES="uAltRam uAltImg" ;;
--kernel-only)	FILES=uAltImg ;;
*)
	echo "usage: $0 [--kernel | --kernel-only]" >&2
	exit 1
	;;
esac

for f in $FILES; do
	if [ ! -f "$OUT/$f" ]; then
		echo "No $OUT/$f: make os, or scripts/build-kernel.sh" >&2
		exit 1
	fi
done
if [ ! -d "$VOLUME" ]; then
	echo "The Nook's drive isn't on the Mac. Under MyNook, plug in" >&2
	echo "and tap \"Share books\"." >&2
	exit 1
fi

mkdir -p "$VOLUME/MyNook-update"
for f in $FILES; do
	# -X: no Apple extra files (._uAltRam) on the Nook's FAT drive
	cp -X "$OUT/$f" "$VOLUME/MyNook-update/$f"
	(cd "$OUT" && shasum -a 256 "$f") \
		> "$VOLUME/MyNook-update/$f.sha256"
	echo "Copied $f: $(cut -c1-16 "$VOLUME/MyNook-update/$f.sha256")..."
done
sync
diskutil eject "$VOLUME"
echo "Ejected. The Nook will install the update and restart."
