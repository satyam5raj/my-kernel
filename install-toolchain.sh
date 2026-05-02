#!/bin/bash
# =============================================================================
# install-toolchain.sh — Build the i686-elf cross-compiler
#
# A cross-compiler produces binaries for a DIFFERENT target than the machine
# you're building on. We need i686-elf (32-bit x86, bare-metal ELF) because:
#   - Your host machine runs x86-64 Linux.
#   - If you compile with the host gcc it will include Linux-specific startup
#     code and the kernel will not boot.
#   - The i686-elf compiler produces pure x86-32 machine code with no OS
#     assumptions — exactly what a kernel needs.
#
# Components built:
#   binutils 2.41 — assembler (as), linker (ld), objdump, etc.
#   gcc      13.2 — C and C++ compiler
#
# This script installs them to $PREFIX (default: ~/opt/cross-i686).
# After running, add $PREFIX/bin to your PATH.
#
# Expected build time: 20–40 minutes depending on your CPU.
# Disk space needed:   ~1.5 GiB (source + build + install).
# =============================================================================

set -e
set -o pipefail

PREFIX="${PREFIX:-$HOME/opt/cross-i686}"   # Install destination
TARGET="i686-elf"                           # Target triplet

# Versions (update if newer releases are available)
BINUTILS_VER="2.41"
GCC_VER="13.2.0"

BINUTILS_URL="https://ftp.gnu.org/gnu/binutils/binutils-${BINUTILS_VER}.tar.xz"
GCC_URL="https://ftp.gnu.org/gnu/gcc/gcc-${GCC_VER}/gcc-${GCC_VER}.tar.xz"

JOBS=$(nproc)   # Number of parallel make jobs

echo "============================================================"
echo "  Building i686-elf cross-compiler"
echo "  Target:  $TARGET"
echo "  Prefix:  $PREFIX"
echo "  Jobs:    $JOBS"
echo "============================================================"

# --- Install build dependencies ---
echo "[1/6] Installing dependencies..."
sudo apt-get update -qq
sudo apt-get install -y \
    build-essential \
    bison flex \
    libgmp-dev libmpc-dev libmpfr-dev \
    texinfo \
    wget xz-utils \
    nasm \
    grub-pc-bin grub-common \
    xorriso mtools \
    qemu-system-x86

mkdir -p "$PREFIX"
mkdir -p /tmp/cross-build
cd /tmp/cross-build

# --- Download sources ---
echo "[2/6] Downloading sources..."
[ -f "binutils-${BINUTILS_VER}.tar.xz" ] || \
    wget -q --show-progress "$BINUTILS_URL"
[ -f "gcc-${GCC_VER}.tar.xz" ] || \
    wget -q --show-progress "$GCC_URL"

echo "[3/6] Extracting..."
[ -d "binutils-${BINUTILS_VER}" ] || tar xf "binutils-${BINUTILS_VER}.tar.xz"
[ -d "gcc-${GCC_VER}" ] || tar xf "gcc-${GCC_VER}.tar.xz"

# --- Build binutils ---
echo "[4/6] Building binutils ${BINUTILS_VER}..."
mkdir -p build-binutils && cd build-binutils
"../binutils-${BINUTILS_VER}/configure" \
    --target="$TARGET" \
    --prefix="$PREFIX" \
    --with-sysroot \
    --disable-nls \
    --disable-werror
make -j"$JOBS"
make install
cd ..

# --- Build GCC (C and C++ only, no libc) ---
echo "[5/6] Building GCC ${GCC_VER} (this takes a while)..."
mkdir -p build-gcc && cd build-gcc
"../gcc-${GCC_VER}/configure" \
    --target="$TARGET" \
    --prefix="$PREFIX" \
    --disable-nls \
    --enable-languages=c,c++ \
    --without-headers
make -j"$JOBS" all-gcc
make -j"$JOBS" all-target-libgcc
make install-gcc
make install-target-libgcc
cd ..

# --- Done ---
echo ""
echo "============================================================"
echo "  Cross-compiler installed to: $PREFIX/bin"
echo "============================================================"
echo ""
echo "  Add this line to your ~/.bashrc or ~/.zshrc:"
echo ""
echo "    export PATH=\"\$PATH:$PREFIX/bin\""
echo ""
echo "  Then run:  source ~/.bashrc"
echo "  Verify:    i686-elf-gcc --version"
echo ""

# Auto-add to bashrc if not already present
BASHRC="$HOME/.bashrc"
LINE="export PATH=\"\$PATH:$PREFIX/bin\""
if ! grep -qF "$PREFIX/bin" "$BASHRC" 2>/dev/null; then
    echo "" >> "$BASHRC"
    echo "# i686-elf cross-compiler (added by install-toolchain.sh)" >> "$BASHRC"
    echo "$LINE" >> "$BASHRC"
    echo "  PATH updated in $BASHRC"
fi
