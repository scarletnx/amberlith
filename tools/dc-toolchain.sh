#!/bin/bash
# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The Dreamcast's SH-4 toolchain from source (docs/Dreamcast.md): binutils, GCC
# for C and newlib, for sh4-elf, little-endian SH-4 single-precision FPU ABI
# (-ml -m4-single-only), every library with a section for each function. GNU's
# two tarballs are held to their signatures and GNU's keyring, itself held to
# its sha256, newlib's to the sha512 sourceware publishes, before anything is
# unpacked.
#
#   tools/dc-toolchain.sh PREFIX    the toolchain in PREFIX, its sources and build under PREFIX.work
#
# It needs a C and C++ compiler, make, curl, gpgv, and GMP, MPFR and MPC's headers for GCC.
set -euo pipefail

BINUTILS=binutils-2.45
GCC=gcc-15.2.0
NEWLIB=newlib-4.6.0.20260123
NEWLIB_SHA512=ffa16d6465c0b429264c46395fa760fbcf072d3ff86e87330ba1f483efcfe66393ef83b03932759444a0ebeaef94d3ca58a59e91ab7b97b2a6ac6be2e7589657
# GNU's main site, its redirector to a near mirror and kernel.org's mirror, tried in that order:
# the keyring is held to its sha256 and each tarball to its signature, so the place a file comes
# from changes nothing
GNU_SITES="https://ftp.gnu.org/gnu https://ftpmirror.gnu.org https://mirrors.kernel.org/gnu"
GNU_KEYRING_SHA256=4ca09b53f83528ed6b73d2e212f03f659fedc7e16da6369f0ae7b6da5c0acf82
TARGET=sh4-elf
FLAGS="-O2 -g -ml -m4-single-only -ffunction-sections -fdata-sections"

[ $# -eq 1 ] || { echo "usage: tools/dc-toolchain.sh PREFIX" >&2; exit 2; }
PREFIX=$(realpath -m "$1")
WORK=$PREFIX.work
JOBS=${JOBS:-$(nproc)}
mkdir -p "$PREFIX" "$WORK"
cd "$WORK"
say() { echo "dc-toolchain: $*"; }
# A step's output to its log, and the log's end on standard error when the step fails
step() {
    local log=$1
    shift
    "$@" > "$log" 2>&1 || {
        echo "dc-toolchain: $* failed in $PWD; the end of $log:" >&2
        tail -n 80 "$log" >&2
        exit 1
    }
}

fetch() { [ -s "$2" ] || curl -sSfL --retry 3 --connect-timeout 30 -o "$2" "$1"; }
# A GNU file from the first site that gives it; each failed site is said
fetch_gnu() {
    local site
    [ -s "$2" ] && return 0
    for site in $GNU_SITES; do
        curl -sSfL --retry 2 --connect-timeout 30 -o "$2" "$site/$1" && return 0
        echo "dc-toolchain: $site/$1 could not be fetched (curl exit $?)" >&2
        rm -f "$2"
    done
    echo "dc-toolchain: no site gave $1: $GNU_SITES" >&2
    return 1
}
fetch_gnu gnu-keyring.gpg gnu-keyring.gpg
echo "$GNU_KEYRING_SHA256  gnu-keyring.gpg" | sha256sum -c -
for file in "binutils/$BINUTILS.tar.xz" "gcc/$GCC/$GCC.tar.xz"; do
    fetch_gnu "$file" "$(basename "$file")"
    fetch_gnu "$file.sig" "$(basename "$file").sig"
    gpgv --keyring ./gnu-keyring.gpg "$(basename "$file").sig" "$(basename "$file")"
done
fetch "https://sourceware.org/pub/newlib/$NEWLIB.tar.gz" "$NEWLIB.tar.gz"
echo "$NEWLIB_SHA512  $NEWLIB.tar.gz" | sha512sum -c -
sha256sum "$BINUTILS.tar.xz" "$GCC.tar.xz" "$NEWLIB.tar.gz"

for archive in "$BINUTILS.tar.xz" "$GCC.tar.xz" "$NEWLIB.tar.gz"; do
    [ -d "${archive%.tar.*}" ] || tar xf "$archive"
done

say "binutils"
mkdir -p binutils-build && cd binutils-build
step configure.log ../$BINUTILS/configure --prefix="$PREFIX" --target=$TARGET --disable-nls \
    --disable-werror --disable-gprofng --disable-sim --disable-gdb
step make.log make -j"$JOBS" MAKEINFO=true
step install.log make install MAKEINFO=true
cd "$WORK"
export PATH="$PREFIX/bin:$PATH"

say "gcc, its compiler and libgcc"
mkdir -p gcc-build && cd gcc-build
step configure.log env CFLAGS_FOR_TARGET="$FLAGS" ../$GCC/configure --prefix="$PREFIX" --target=$TARGET \
    --with-endian=little --with-multilib-list=m4-single-only --enable-languages=c --with-newlib \
    --without-headers --disable-nls --disable-shared --disable-threads --disable-libssp \
    --disable-libgomp --disable-libquadmath --disable-libatomic --disable-werror
step make.log make -j"$JOBS" all-gcc all-target-libgcc MAKEINFO=true
step install.log make install-gcc install-target-libgcc MAKEINFO=true
cd "$WORK"

say "newlib, its libc and libm"
mkdir -p newlib-build && cd newlib-build
step configure.log env CFLAGS_FOR_TARGET="$FLAGS" ../$NEWLIB/configure --prefix="$PREFIX" \
    --target=$TARGET --disable-newlib-supplied-syscalls \
    --enable-newlib-io-long-long --enable-newlib-io-c99-formats --disable-nls
step make.log make -j"$JOBS" all-target-newlib MAKEINFO=true
step install.log make install-target-newlib MAKEINFO=true
cd "$WORK"

"$PREFIX/bin/$TARGET-gcc" --version | head -1
say "done: $PREFIX"
