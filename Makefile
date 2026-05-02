# =============================================================================
# Makefile — MiniKernel Build System
#
# USAGE:
#   make          — build the kernel ISO
#   make run      — build and launch in QEMU
#   make debug    — build and launch QEMU with GDB server on port 1234
#   make clean    — remove all build artifacts
#   make dump     — disassemble the kernel ELF (requires objdump)
#
# TOOLCHAIN:
#   This Makefile uses a cross-compiler targeting i686-elf (bare-metal x86-32).
#   The cross-compiler MUST be on your PATH. See Step-by-step.md for how to
#   build it, or install it via the install-toolchain.sh script.
#
#   If you have a native gcc on Linux x86-64 you can try substituting
#   i686-elf-gcc with gcc -m32, but the cross-compiler is more reliable.
# =============================================================================

# ---------------------------------------------------------------------------
# Toolchain — change CC/CXX/AS to match your cross-compiler prefix
# ---------------------------------------------------------------------------
CC      := i686-elf-gcc
CXX     := i686-elf-g++
AS      := nasm
LD      := i686-elf-ld
OBJCOPY := i686-elf-objcopy

# ---------------------------------------------------------------------------
# Flags
# ---------------------------------------------------------------------------

# C compiler flags:
#   -std=c17             Use C17 standard
#   -ffreestanding       No standard library, no startup files
#   -O2                  Optimise for speed (avoid -O0 which hides bugs)
#   -Wall -Wextra        Maximum warnings
#   -fno-stack-protector No GCC stack canaries (no libc to supply __stack_chk_fail)
#   -mno-red-zone        Disable the x86-64 red zone (not applicable on i686,
#                        but good habit)
#   -nostdlib            Don't link any standard libraries
CFLAGS  := -std=c17 -ffreestanding -O2 -Wall -Wextra \
            -fno-stack-protector -nostdlib \
            -I. -Iinclude

# C++ compiler flags: same as C plus:
#   -std=c++17           C++17 standard
#   -fno-exceptions      Disable C++ exceptions (requires libgcc)
#   -fno-rtti            Disable RTTI (requires libstdc++)
CXXFLAGS := -std=c++17 -ffreestanding -O2 -Wall -Wextra \
             -fno-stack-protector -fno-exceptions -fno-rtti \
             -nostdlib -I. -Iinclude

# NASM flags:
#   -f elf32    Output 32-bit ELF object files
#   -g          Include debug information
ASFLAGS := -f elf32 -g

# Linker flags:
#   -T linker.ld              Use our linker script
#   -nostdlib                 Don't use any standard libraries
#   --build-id=none           Don't embed a build-id section (simplifies output)
LDFLAGS := -T linker.ld -nostdlib --build-id=none

# ---------------------------------------------------------------------------
# Source files — grouped by subsystem
# ---------------------------------------------------------------------------

# Assembly sources (boot, ISRs, context switch, GDT flush)
ASM_SRCS := boot/boot.asm \
             arch/x86/isr.asm \
             arch/x86/gdt_flush.asm

# C sources
C_SRCS   := arch/x86/gdt.c \
             arch/x86/idt.c \
             arch/x86/irq.c \
             arch/x86/tss.c \
             mm/pmm.c \
             mm/vmm.c \
             mm/heap.c \
             drivers/vga.c \
             drivers/serial.c \
             drivers/timer.c \
             drivers/keyboard.c \
             lib/string.c \
             lib/printf.c \
             kernel/panic.c

# C++ sources
CXX_SRCS := kernel/main.cpp

# ---------------------------------------------------------------------------
# Object files (placed in build/ directory to keep sources clean)
# ---------------------------------------------------------------------------
BUILD_DIR := build

ASM_OBJS  := $(patsubst %.asm, $(BUILD_DIR)/%.o, $(ASM_SRCS))
C_OBJS    := $(patsubst %.c,   $(BUILD_DIR)/%.o, $(C_SRCS))
CXX_OBJS  := $(patsubst %.cpp, $(BUILD_DIR)/%.o, $(CXX_SRCS))

ALL_OBJS  := $(ASM_OBJS) $(C_OBJS) $(CXX_OBJS)

# ---------------------------------------------------------------------------
# Output targets
# ---------------------------------------------------------------------------
KERNEL_ELF := build/kernel.elf
ISO_FILE   := build/mykernel.iso
ISO_DIR    := iso

# ---------------------------------------------------------------------------
# Default target
# ---------------------------------------------------------------------------
.PHONY: all
all: $(ISO_FILE)
	@echo ""
	@echo "  Build complete: $(ISO_FILE)"
	@echo "  Run with:  make run"
	@echo "  Debug with: make debug"

# ---------------------------------------------------------------------------
# Link the kernel ELF
# ---------------------------------------------------------------------------
$(KERNEL_ELF): $(ALL_OBJS)
	@echo "[LD]  Linking kernel..."
	@mkdir -p $(BUILD_DIR)
	$(LD) $(LDFLAGS) -o $@ $^
	@echo "[LD]  Kernel ELF: $@"
	@size $@

# ---------------------------------------------------------------------------
# Assemble NASM sources
# ---------------------------------------------------------------------------
$(BUILD_DIR)/%.o: %.asm
	@mkdir -p $(dir $@)
	@echo "[AS]  $<"
	$(AS) $(ASFLAGS) -o $@ $<

# ---------------------------------------------------------------------------
# Compile C sources
# ---------------------------------------------------------------------------
$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "[CC]  $<"
	$(CC) $(CFLAGS) -c -o $@ $<

# ---------------------------------------------------------------------------
# Compile C++ sources
# ---------------------------------------------------------------------------
$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo "[CXX] $<"
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ---------------------------------------------------------------------------
# Build the bootable ISO with GRUB2
# ---------------------------------------------------------------------------
$(ISO_FILE): $(KERNEL_ELF)
	@echo "[ISO] Building bootable ISO..."
	@cp $(KERNEL_ELF) $(ISO_DIR)/boot/kernel.elf
	@grub-mkrescue -o $@ $(ISO_DIR) 2>/dev/null
	@echo "[ISO] Created: $@"

# ---------------------------------------------------------------------------
# Run in QEMU
#   -cdrom        Boot from the ISO
#   -m 128M       Give the VM 128 MiB of RAM
#   -serial stdio Redirect COM1 to your terminal (kernel debug output)
#   -no-reboot    Don't restart on triple-fault (makes crashes obvious)
#   -display sdl  Show VGA screen in an SDL window (or 'curses' for terminal)
# ---------------------------------------------------------------------------
.PHONY: run
run: $(ISO_FILE)
	@echo "[QEMU] Starting MiniKernel..."
	qemu-system-i386 \
		-cdrom $(ISO_FILE) \
		-m 128M \
		-serial stdio \
		-no-reboot \
		-no-shutdown

# ---------------------------------------------------------------------------
# Debug: start QEMU with GDB stub, then connect with: gdb build/kernel.elf
# ---------------------------------------------------------------------------
.PHONY: debug
debug: $(ISO_FILE)
	@echo "[QEMU] Starting in debug mode (GDB port 1234)..."
	@echo "       Connect GDB with: gdb build/kernel.elf"
	@echo "       Then type:        target remote localhost:1234"
	qemu-system-i386 \
		-cdrom $(ISO_FILE) \
		-m 128M \
		-serial stdio \
		-no-reboot \
		-no-shutdown \
		-s -S

# ---------------------------------------------------------------------------
# Disassemble the kernel (useful for debugging)
# ---------------------------------------------------------------------------
.PHONY: dump
dump: $(KERNEL_ELF)
	i686-elf-objdump -d -M intel $(KERNEL_ELF) | less

# ---------------------------------------------------------------------------
# Clean build artifacts
# ---------------------------------------------------------------------------
.PHONY: clean
clean:
	@echo "[CLEAN] Removing build artifacts..."
	@rm -rf $(BUILD_DIR)
	@rm -f $(ISO_DIR)/boot/kernel.elf
	@echo "[CLEAN] Done."
