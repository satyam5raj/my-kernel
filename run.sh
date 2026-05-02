#!/bin/bash
# =============================================================================
# run.sh — Quick launcher for MiniKernel in QEMU
#
# Usage:
#   ./run.sh           Normal run (VGA display + serial to terminal)
#   ./run.sh debug     Debug mode (pause at boot, wait for GDB)
#   ./run.sh nographic No SDL window (serial output only — useful on servers)
# =============================================================================

set -e

ISO="build/mykernel.iso"

if [ ! -f "$ISO" ]; then
    echo "[run.sh] ISO not found. Building first..."
    make
fi

case "${1:-}" in
    debug)
        echo "[run.sh] Debug mode: QEMU paused, waiting for GDB on port 1234"
        echo "         In another terminal: gdb build/kernel.elf"
        echo "         GDB command:          target remote localhost:1234"
        qemu-system-i386 \
            -cdrom "$ISO" \
            -m 128M \
            -serial stdio \
            -no-reboot \
            -no-shutdown \
            -s -S
        ;;
    nographic)
        echo "[run.sh] Headless mode (serial output only)"
        qemu-system-i386 \
            -cdrom "$ISO" \
            -m 128M \
            -nographic \
            -no-reboot \
            -no-shutdown
        ;;
    *)
        echo "[run.sh] Starting MiniKernel..."
        qemu-system-i386 \
            -cdrom "$ISO" \
            -m 128M \
            -serial stdio \
            -no-reboot \
            -no-shutdown
        ;;
esac
