# The box the Nook's kernel is built in. The kernel is Linux 3.0
# (2011), and today's compilers can't build it cleanly; p3 itself was
# built with GCC 4.7.2. Ubuntu 14.04 still ships a GCC 4.7 cross
# compiler, but only for x86-64 machines, so on an Apple Silicon Mac
# this runs under emulation (slower, but nothing else changes).
FROM --platform=linux/amd64 ubuntu:14.04

RUN apt-get update && apt-get install -y --no-install-recommends \
	bc gcc gcc-4.7-arm-linux-gnueabi libc6-dev make patch perl \
	u-boot-tools \
	&& rm -rf /var/lib/apt/lists/*

# The kernel's build calls the compiler by its usual name.
RUN ln -s /usr/bin/arm-linux-gnueabi-gcc-4.7 \
	/usr/local/bin/arm-linux-gnueabi-gcc

# /k holds the unpacked source (a Docker volume: see
# scripts/build-kernel.sh); a new volume takes this folder's owner.
RUN useradd -m -u 1000 builder && mkdir /k && chown builder /k
USER builder
WORKDIR /home/builder
