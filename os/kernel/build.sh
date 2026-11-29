#!/bin/sh
# Runs inside the kernel's build box (os/kernel/Dockerfile), started
# by scripts/build-kernel.sh, with the repo at /src (read-only), the
# output folder at /out and the source unpacked under /k (a Docker
# volume, where capitals count in file names).
set -e

SRC=ti-omap-encore-kernel3-bf1603b
M="ARCH=arm CROSS_COMPILE=arm-linux-gnueabi-"

# A fresh tree each time, so a patch taken out of os/kernel/patches
# doesn't linger.
cd /k
rm -rf linux
mkdir linux
tar -C linux --strip-components=1 -xzf "/src/vendor/$SRC.tar.gz"
cd linux

for p in /src/os/kernel/patches/*.patch; do
	[ -e "$p" ] || continue
	echo "Patch: $(basename "$p")"
	patch -p1 --quiet < "$p"
done

# p3's config, then MyNook's changes (os/kernel/mynook.config): each
# setting there replaces p3's line for that option. "-mynook" marks
# the build in /proc/version.
cp /src/os/kernel/p3.config .config
grep -E '^(CONFIG_[A-Za-z0-9_]+=|# CONFIG_[A-Za-z0-9_]+ is not set$)' \
	/src/os/kernel/mynook.config > /tmp/mynook.config || true
for opt in $(sed -r 's/^# (CONFIG_[A-Za-z0-9_]+) is not set$/\1/;
		     s/^(CONFIG_[A-Za-z0-9_]+)=.*/\1/' /tmp/mynook.config); do
	sed -i -r "/^$opt=/d; /^# $opt is not set$/d" .config
done
cat /tmp/mynook.config >> .config
sed -i 's/^CONFIG_LOCALVERSION=.*/CONFIG_LOCALVERSION="-mynook"/' .config
make $M oldnoconfig >/dev/null

# What changed against p3, after the config tool settled everything
# that depends on MyNook's changes.
echo "Config, against p3:"
diff /src/os/kernel/p3.config .config | grep '^[<>] ' | grep CONFIG \
	|| true

# The builder's name in /proc/version is a fixed one, not the Mac's.
make $M -j"$(nproc)" uImage LOADADDR=0x80008000 \
	KBUILD_BUILD_USER=mynook KBUILD_BUILD_HOST=build >/dev/null
cp arch/arm/boot/uImage /out/uAltImg
