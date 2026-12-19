#!/bin/sh
# Cross-builds libgpiod v1 (the API the course slides use) for aarch64 and installs it into $1.
# Used only by CI: on the VM the Buildroot toolchain already has libgpiod in its sysroot.
# Ubuntu's own libgpiod is v2 (different API), so we build v1 from the official repository.
set -eu
PREFIX=${1:?usage: build-libgpiod-arm64.sh <install-prefix>}
WORK=$(mktemp -d)
git clone --quiet --depth 1 --branch v1.6.x https://github.com/brgl/libgpiod.git "$WORK/libgpiod"
cd "$WORK/libgpiod"
./autogen.sh --host=aarch64-linux-gnu --prefix="$PREFIX" --enable-tools=no --enable-bindings-cxx=no >/dev/null
make -j"$(nproc)" >/dev/null
make install >/dev/null
echo "libgpiod v1 installed to $PREFIX"
