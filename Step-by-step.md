# MiniKernel — Step-by-Step Guide

> **Who this is for:** Anyone who wants to understand how an x86 kernel is built from scratch.  
> **What you need:** A Linux machine (Ubuntu 20.04+ or similar), ~2 GiB free disk space, internet access.  
> **What you'll build:** A bootable OS kernel that runs in QEMU with memory management, interrupts, VGA output, and a basic shell.

---

## Table of Contents

1. [What is a Kernel?](#1-what-is-a-kernel)
2. [How does this kernel boot?](#2-how-does-this-kernel-boot)
3. [Project Structure Explained](#3-project-structure-explained)
4. [Step 1 — Install Dependencies](#step-1--install-dependencies)
5. [Step 2 — Build the Cross-Compiler](#step-2--build-the-cross-compiler)
6. [Step 3 — Build the Kernel](#step-3--build-the-kernel)
7. [Step 4 — Run in QEMU](#step-4--run-in-qemu)
8. [Step 5 — Debug with GDB](#step-5--debug-with-gdb)
9. [How Each Subsystem Works](#how-each-subsystem-works)
   - [Boot Process](#boot-process)
   - [GDT — Global Descriptor Table](#gdt--global-descriptor-table)
   - [IDT — Interrupt Descriptor Table](#idt--interrupt-descriptor-table)
   - [PMM — Physical Memory Manager](#pmm--physical-memory-manager)
   - [VMM — Virtual Memory Manager](#vmm--virtual-memory-manager)
   - [Kernel Heap — kmalloc/kfree](#kernel-heap--kmallocker)
   - [VGA Driver](#vga-driver)
   - [Serial Driver](#serial-driver)
   - [PIT Timer Driver](#pit-timer-driver)
   - [Keyboard Driver](#keyboard-driver)
10. [Development Phases Roadmap](#development-phases-roadmap)
11. [Common Errors and Fixes](#common-errors-and-fixes)
12. [Useful QEMU Commands](#useful-qemu-commands)
13. [Useful GDB Commands for Kernel Debugging](#useful-gdb-commands-for-kernel-debugging)

---

## 1. What is a Kernel?

A kernel is the **core of an operating system**. It is the first real software that runs after the bootloader. It is responsible for:

| Responsibility | What it does |
|---|---|
| Memory management | Tracks which RAM is free/used; maps virtual → physical addresses |
| Process management | Creates, schedules, and destroys processes |
| Interrupt handling | Responds to hardware events (keyboard, timer, disk) |
| Device drivers | Talks to hardware (VGA screen, serial port, disk) |
| File system | Organises data on disk or RAM |
| System calls | Provides services to user programs (read, write, fork…) |

This kernel is **monolithic** — all of the above lives in one program running in CPU Ring 0 (the highest privilege level). Linux and Windows NT are also monolithic kernels.

---

## 2. How does this kernel boot?

```
Power on
   │
   ▼
BIOS / UEFI
   │  (runs from ROM; POST, detects hardware)
   ▼
GRUB2 (bootloader stored on the boot disk / ISO)
   │  (reads grub.cfg, loads kernel ELF + any modules into RAM)
   ▼
boot/boot.asm (_start label)
   │  (sets up a 16 KiB stack; passes EAX=magic, EBX=mbi to kmain)
   ▼
kernel/main.cpp (kmain function)
   │  (initialises every subsystem in order)
   ▼
Interactive shell loop
```

GRUB hands us control in **32-bit protected mode** with:
- A20 line enabled (full 32-bit address space available)
- Interrupts disabled (we re-enable them after setup)
- EAX = `0x36D76289` (Multiboot2 magic — proves GRUB loaded us)
- EBX = physical address of the Multiboot2 info structure (memory map, etc.)

---

## 3. Project Structure Explained

```
my-kernel/
├── boot/           First code to run — Multiboot2 header, sets up stack
├── arch/x86/       CPU-specific: GDT, IDT, ISR trampolines, TSS
├── mm/             Memory management: PMM (frames), VMM (paging), Heap
├── drivers/        Hardware: VGA, Serial, Timer (PIT), Keyboard
├── kernel/         High-level kernel: main entry, panic handler
├── lib/            No-libc utilities: string ops, printf
├── include/        Public headers (stdint.h, multiboot2.h)
├── iso/            ISO filesystem template (grub.cfg lives here)
├── linker.ld       Tells ld where to place each section in memory
├── Makefile        Build system
├── run.sh          QEMU launch helper
└── install-toolchain.sh  Builds the i686-elf cross-compiler
```

**Why a cross-compiler?**  
Your host machine runs 64-bit Linux. A regular `gcc` produces 64-bit code AND links against glibc (the C standard library). Our kernel cannot use glibc — it IS the lowest layer. We need a compiler that produces pure 32-bit x86 machine code with no OS dependencies: `i686-elf-gcc`.

---

## Step 1 — Install Dependencies

These packages are needed to build the cross-compiler and run QEMU:

```bash
sudo apt-get update
sudo apt-get install -y \
    build-essential     \  # gcc, make, etc.
    bison flex          \  # needed to build GCC
    libgmp-dev          \  # GCC dependency
    libmpc-dev          \  # GCC dependency
    libmpfr-dev         \  # GCC dependency
    texinfo             \  # needed by binutils docs
    wget xz-utils       \  # download and extract sources
    nasm                \  # assembler for .asm files
    grub-pc-bin         \  # grub-mkrescue tool
    grub-common         \
    xorriso             \  # ISO creation
    mtools              \  # FAT tools used by grub-mkrescue
    qemu-system-x86     \  # x86 virtual machine
    gdb                    # debugger
```

Verify installation:
```bash
nasm --version       # Should print NASM 2.x.x
qemu-system-i386 --version  # Should print QEMU 6.x or 7.x
grub-mkrescue --version     # Should not error
```

---

## Step 2 — Build the Cross-Compiler

Run the provided script. This downloads and compiles GCC + binutils targeting `i686-elf`:

```bash
cd /path/to/my-kernel
chmod +x install-toolchain.sh
./install-toolchain.sh
```

This will:
1. Install build dependencies (asks for sudo).
2. Download `binutils-2.41.tar.xz` and `gcc-13.2.0.tar.xz` from GNU FTP.
3. Configure and build binutils (linker, assembler, objdump).
4. Configure and build GCC with only C and C++ support, no libc.
5. Install everything to `~/opt/cross-i686/bin/`.
6. Add the install path to your `~/.bashrc`.

**Expected time:** 20–40 minutes on a modern laptop.

After the script finishes:

```bash
source ~/.bashrc                    # Reload PATH
i686-elf-gcc --version              # Should show: i686-elf-gcc (GCC) 13.2.0
i686-elf-ld --version               # Should show: GNU ld ... i686-elf
```

If `i686-elf-gcc` is not found, manually add to PATH:
```bash
export PATH="$PATH:$HOME/opt/cross-i686/bin"
```

---

## Step 3 — Build the Kernel

```bash
cd /path/to/my-kernel
make
```

**What happens during make:**

1. **`[AS]` steps** — NASM assembles `.asm` files to `.o` ELF objects.
   - `boot/boot.asm` → Multiboot2 header + `_start` function
   - `arch/x86/isr.asm` → 256 interrupt trampolines  
   - `arch/x86/gdt_flush.asm` → `gdt_flush()` function

2. **`[CC]` steps** — `i686-elf-gcc` compiles each `.c` file to a `.o` object.
   - Each file is compiled independently with `-ffreestanding -nostdlib`.

3. **`[CXX]` steps** — `i686-elf-g++` compiles `.cpp` files.
   - `kernel/main.cpp` contains the `kmain()` entry function.

4. **`[LD]` step** — `i686-elf-ld` links all `.o` files using `linker.ld`.
   - Places `.multiboot2` first (GRUB scans first 32 KiB).
   - Loads everything at physical address `0x00100000` (1 MiB).
   - Produces `build/kernel.elf`.

5. **`[ISO]` step** — `grub-mkrescue` packs `build/kernel.elf` + `iso/boot/grub/grub.cfg` into a bootable `build/mykernel.iso`.

**Successful build output:**
```
[AS]  boot/boot.asm
[AS]  arch/x86/isr.asm
[AS]  arch/x86/gdt_flush.asm
[CC]  arch/x86/gdt.c
[CC]  arch/x86/idt.c
...
[LD]  Linking kernel...
[LD]  Kernel ELF: build/kernel.elf
   text    data     bss     dec     hex filename
  38420    1024    2048   41492    a214 build/kernel.elf
[ISO] Building bootable ISO...
[ISO] Created: build/mykernel.iso

  Build complete: build/mykernel.iso
  Run with:  make run
```

---

## Step 4 — Run in QEMU

```bash
make run
```

Or equivalently:
```bash
./run.sh
```

**What you should see:**

In the **QEMU window** (VGA output):
```
  __  __ _       _ _  __                    _
 |  \/  (_)_ __ (_) |/ /___ _ __ _ __   ___| |
 ...

  Mini Linux Kernel — Educational x86 OS

[BOOT] Multiboot2 magic OK (0x36D76289)
[BOOT] Memory: lower=639 KiB, upper=130048 KiB (127 MiB total)

[INIT] Setting up GDT...
[INIT] GDT installed (kernel/user code+data + TSS)
[INIT] Setting up IDT + PIC...
[INIT] IDT installed (256 vectors, PIC remapped to 0x20-0x2F)

[INIT] Initialising Physical Memory Manager...
[PMM] Total frames: 32768  Free: 30021  (117 MiB available)
[INIT] Initialising Virtual Memory Manager (paging)...
[VMM] Paging enabled. Kernel identity-mapped 0–4MiB.
[INIT] Initialising kernel heap...
[HEAP] Initialised at 0x01000000, initial size 4096 KiB

[INIT] Starting PIT timer at 100 Hz...
[TIMER] PIT initialised at 100 Hz (divisor=11931)
[INIT] Starting PS/2 keyboard driver...
[KBD] PS/2 keyboard driver initialised.

[INIT] Enabling interrupts (STI)...
[INIT] Interrupts enabled.

=== MiniKernel booted successfully! ===

Kernel heap test:
  kmalloc(64)  = 0x01000010
  kmalloc(128) = 0x01000068
[HEAP] Used: 0 B (0 blocks)  Free: 4194304 B (1 blocks)

Uptime: 0 ms

[SHELL] Basic echo shell (type and press Enter):
minikernel>
```

In your **terminal** (serial output via `-serial stdio`):
- The same text appears because `kprintf()` writes to both VGA and COM1.

**Available shell commands:**

| Command | Description |
|---|---|
| `help` | List available commands |
| `uptime` | Show milliseconds and ticks since boot |
| `heap` | Show heap usage statistics |
| `clear` | Clear the screen |

---

## Step 5 — Debug with GDB

**Terminal 1 — Start QEMU paused:**
```bash
make debug
# or: ./run.sh debug
```
QEMU starts but pauses immediately (the `-S` flag). It waits for GDB to connect.

**Terminal 2 — Connect GDB:**
```bash
gdb build/kernel.elf
```
Inside GDB:
```gdb
(gdb) target remote localhost:1234    # Connect to QEMU
(gdb) break kmain                     # Set breakpoint at kernel entry
(gdb) continue                        # Resume execution
(gdb) next                            # Step over one line
(gdb) step                            # Step into a function
(gdb) print cursor_col                # Inspect a variable
(gdb) x/10x 0xB8000                   # Examine VGA memory
(gdb) info registers                  # Show all CPU registers
(gdb) backtrace                       # Show call stack
```

**Tip:** Add `-g` to CFLAGS in the Makefile for full debug symbols (line numbers in GDB output).

---

## How Each Subsystem Works

### Boot Process

**Files:** `boot/boot.asm`, `kernel/main.cpp`

```
GRUB loads kernel.elf at 0x100000
   │
   ▼
_start (boot.asm)
   ├── Sets ESP = stack_top  (creates a 16 KiB initial stack)
   ├── Pushes EBX (Multiboot2 info pointer)
   ├── Pushes EAX (Multiboot2 magic)
   └── Calls kmain()
```

The stack is crucial — without it, `CALL` and `PUSH` instructions would write to garbage addresses and immediately crash.

The `__attribute__((packed))` annotations on structs prevent the compiler from inserting padding bytes between fields. Hardware structures (GDT, IDT, Multiboot2 tags) have exact byte layouts that the CPU expects.

---

### GDT — Global Descriptor Table

**Files:** `arch/x86/gdt.c`, `arch/x86/gdt_flush.asm`

**Why we need it:** x86 protected mode requires a GDT. Without it, memory accesses will fault.

**What it does:** Defines 5 memory "segments":
```
Selector 0x00 — Null       (required by CPU spec)
Selector 0x08 — Ring 0 Code (kernel can execute here)
Selector 0x10 — Ring 0 Data (kernel can read/write here)
Selector 0x18 — Ring 3 Code (user programs execute here)
Selector 0x20 — Ring 3 Data (user programs read/write here)
Selector 0x28 — TSS        (Task State Segment for syscall stack)
```

**Flat model:** All segments have base=0 and limit=4 GiB. This means segmentation is effectively disabled — all protection comes from paging.

**Loading the GDT:**
1. `gdt_install()` fills the `gdt[]` array of descriptors.
2. Calls `gdt_flush()` which executes `LGDT` to load the GDTR register.
3. `gdt_flush.asm` does a far-jump (`jmp 0x08:.flush_cs`) to reload CS with the new kernel code selector.

---

### IDT — Interrupt Descriptor Table

**Files:** `arch/x86/idt.c`, `arch/x86/isr.asm`, `arch/x86/irq.c`

**Why we need it:** Without an IDT, any exception (divide by zero, invalid opcode) or hardware interrupt causes a CPU triple-fault and reboot.

**The PIC remap problem:**
The IBM PC BIOS maps hardware IRQs 0–7 to CPU interrupt vectors 8–15. These overlap with CPU exception vectors (e.g., vector 13 = General Protection Fault). We fix this by sending the 8259 PIC a new set of vector offsets:
- IRQ 0–7  → vectors 32–39 (0x20–0x27)
- IRQ 8–15 → vectors 40–47 (0x28–0x2F)

**ISR trampolines (isr.asm):**
We cannot point the IDT directly at a C function because:
1. The CPU pushes error codes on some exceptions but not others (the C function would read wrong values).
2. We must save ALL registers before calling C.
3. We must return with `IRET`, not `RET`.

So each of 256 stubs: pushes a dummy error code if needed, pushes the vector number, and jumps to a shared `isr_common_stub` or `irq_common_stub` that does `PUSHA`, calls C, `POPA`, then `IRET`.

**Flow for keyboard press:**
```
User presses a key
   → PS/2 controller asserts IRQ1 line
   → PIC signals interrupt vector 33 (0x21) to CPU
   → CPU finishes current instruction
   → CPU pushes EFLAGS, CS, EIP on stack
   → CPU jumps to IDT entry 33 → irq1 stub in isr.asm
   → irq1 stub pushes 0 (dummy err) + 33 (vector) + PUSHA
   → irq_common_stub calls irq_handler() in irq.c
   → irq_handler() calls irq_handlers[1] = keyboard_irq_handler()
   → keyboard_irq_handler reads scan code from port 0x60
   → Converts to ASCII, pushes into ring buffer
   → Returns → irq_eoi() sends 0x20 to PIC
   → POPA + IRET restores CPU state
   → CPU resumes the interrupted code
```

---

### PMM — Physical Memory Manager

**Files:** `mm/pmm.c`, `mm/pmm.h`

**The problem it solves:** The kernel needs to know which 4 KiB chunks of RAM are free to use. Without this, we'd overwrite data we need.

**Data structure:** A flat bitmap. One bit per 4 KiB frame.
- Bit = 1 → frame is FREE
- Bit = 0 → frame is IN USE

For 128 MiB RAM: 128 MiB / 4 KiB = 32,768 frames → 32,768 bits = 4,096 bytes = 4 KiB of bitmap. Very efficient!

**Initialisation from Multiboot2:**
GRUB provides a memory map listing which regions are "available" (usable RAM) and which are "reserved" (BIOS, memory-mapped I/O, etc.). We:
1. Mark everything as used.
2. Mark only "available" regions as free.
3. Re-mark the kernel image and bitmap itself as used.

**Allocation:** Scans the bitmap for the first '1' bit, clears it, returns `frame_index × 4096` as the physical address.

---

### VMM — Virtual Memory Manager

**Files:** `mm/vmm.c`, `mm/vmm.h`

**The problem it solves:** Without paging, every kernel and user program shares the same physical address space. Any bug in one program corrupts another. Paging lets us give each process its own isolated virtual address space.

**How x86 paging works:**
```
Virtual address: [31:22 PD index] [21:12 PT index] [11:0 byte offset]
                       ↓                  ↓                ↓
                Page Directory    Page Table           Page Frame
                (CR3 → this)      (PD[index] → this)  (PT[index] → this)
```

- CR3 register → physical address of Page Directory (1024 × 4-byte entries)
- PD entry → physical address of Page Table (1024 × 4-byte entries)
- PT entry → physical address of the 4 KiB page frame + flags

**Enabling paging:**
```c
mov cr3, pd_physical_address  // Load page directory
mov eax, cr0
or  eax, 0x80000000           // Set PG bit
mov cr0, eax                  // Paging is now ON
```

After this instruction, EVERY memory access is translated by the MMU. If the translation fails (page not present), CPU triggers interrupt 14 (Page Fault).

**Identity mapping:** We map virtual address X → physical address X for the first 4 MiB. This way, after enabling paging, EIP still points to valid code.

---

### Kernel Heap — kmalloc/kfree

**Files:** `mm/heap.c`, `mm/heap.h`

**The problem:** PMM allocates 4 KiB pages, but we often need smaller allocations (a 64-byte structure, a 256-byte buffer). The heap provides byte-granularity allocation.

**Data structure:** Linked list of blocks. Each block has:
```
[block_header_t][  payload (returned to caller)  ][block_header_t][...]
```

`block_header_t` stores:
- `size`: total block size including header (bit 0 = in-use flag)
- `next`, `prev`: pointers to next/prev free blocks

**Allocation:**
1. Walk the free list for a block large enough.
2. If the block is much larger than needed, split it.
3. Mark as used (set bit 0 of size), return pointer past header.

**Deallocation:**
1. Mark block as free (clear bit 0).
2. Check if the next adjacent block is also free → merge them.
3. Insert back into the sorted free list.

**Heap growth:** When no free block is large enough, call `vmm_map_page()` + `pmm_alloc_frame()` to map more pages.

---

### VGA Driver

**Files:** `drivers/vga.c`, `drivers/vga.h`

**How VGA text mode works:**
The VGA hardware maps a 2-byte-per-cell text buffer directly to physical memory at `0xB8000`:
```
0xB8000: [char_byte][attr_byte][char_byte][attr_byte] ... (80×25 = 4000 bytes)
```

`attr_byte` = `(background << 4) | foreground` where colours are 4-bit values (16 colours).

Writing `0xB8000[row * 80 + col * 2]     = ASCII code`
         `0xB8000[row * 80 + col * 2 + 1] = attribute`

…immediately updates the display. No GPU command, no DMA.

**Cursor:** The blinking hardware cursor position is set by writing to CRTC registers:
```c
outb(0x3D4, 14);  outb(0x3D5, pos >> 8);   // cursor high
outb(0x3D4, 15);  outb(0x3D5, pos & 0xFF); // cursor low
```
where `pos = row * 80 + col`.

**Scrolling:** When the cursor reaches row 25, copy every row up by one (`memcpy`), clear the bottom row.

---

### Serial Driver

**Files:** `drivers/serial.c`, `drivers/serial.h`

**Why serial?** A serial terminal works before VGA is initialised, and QEMU can forward COM1 output to your terminal with `-serial stdio`. If the kernel crashes before VGA is set up, you still see the crash message.

**The UART chip (16550)** communicates via I/O ports:
- Port `0x3F8+0` = TX/RX data
- Port `0x3F8+3` = Line Control Register (data bits, parity, stop bits, DLAB)
- Port `0x3F8+5` = Line Status Register (TX empty, RX ready)

**8N1 at 115200 baud** means: 8 data bits, No parity, 1 stop bit, at 115200 bits/second. The divisor for the baud rate is `1193182 / (16 × 115200) = 1`.

**Writing a byte:**
1. Read Line Status Register, spin-wait until bit 5 (TX empty) is set.
2. Write the byte to port `0x3F8`.

---

### PIT Timer Driver

**Files:** `drivers/timer.c`, `drivers/timer.h`

**The Intel 8253/8254 Programmable Interval Timer** has a fixed input clock of 1.193182 MHz. We program it to divide this down to our desired tick rate:

```
Divisor = 1,193,182 / desired_Hz
For 100 Hz: Divisor = 11,931
```

We program Channel 0 (connected to IRQ0) in Mode 3 (square wave). After programming, the PIT fires IRQ0 exactly 100 times per second.

Each IRQ0 triggers our `timer_irq_handler()` which increments `tick_count`. The kernel can read this for:
- `timer_ms()` = `tick_count * 1000 / hz`
- `timer_sleep(ms)` = wait until `tick_count >= target`

In Phase 3+, `timer_irq_handler()` will call `scheduler_tick()` to preempt the current process every 10 ms.

---

### Keyboard Driver

**Files:** `drivers/keyboard.c`, `drivers/keyboard.h`

**Scan codes vs ASCII:** The PS/2 keyboard doesn't send ASCII. It sends "scan codes" — numbers identifying physical keys. Key 0x1E = the 'A' key. We translate using a lookup table.

**Flow:**
1. User presses a key → PS/2 controller sends scan code byte to port `0x60`.
2. PS/2 controller asserts IRQ1.
3. Our handler reads from port `0x60`.
4. If bit 7 is set → key released → update shift state and return.
5. If bit 7 is clear → key pressed → translate to ASCII using table.
6. Push ASCII character into 256-byte ring buffer.

**Ring buffer:** The buffer has a `head` (write position) and `tail` (read position). Characters are written at `head`, read at `tail`. The buffer is "full" when `(head+1) % SIZE == tail`, and "empty" when `head == tail`.

---

## Development Phases Roadmap

Building a kernel takes time. Here's the recommended order. Each phase builds on the previous.

### Phase 0 ✅ (complete in this codebase)
**Bare metal boot**
- [x] Multiboot2 header in `boot.asm`
- [x] VGA text driver (80×25, colours, scrolling)
- [x] Serial (COM1) driver for debug output
- [x] GDT installed (flat 32-bit mode, Ring 0 + Ring 3 segments)
- [x] IDT installed (256 vectors, PIC remapped)
- [x] CPU exception handlers (print + halt)
- [x] IRQ dispatch table
- [x] PMM (bitmap physical frame allocator)
- [x] VMM (two-level paging, identity map first 4 MiB)
- [x] Kernel heap (kmalloc / kfree with boundary tags)
- [x] PIT timer at 100 Hz
- [x] PS/2 keyboard driver (IRQ1, scan code translation, ring buffer)
- [x] Basic interactive shell (echo, uptime, heap, clear)

### Phase 1 — Multitasking
**Goal:** Multiple processes running concurrently.

Files to add:
```
proc/process.c/.h  — PCB (Process Control Block): PID, state, page dir, kernel stack
proc/scheduler.c/.h — Round-robin scheduler with time slices
arch/x86/context.asm — switch_context(): save/restore ESP, switch CR3
syscall/syscall.c/.h — int 0x80 dispatch (SYS_EXIT, SYS_GETPID, SYS_FORK)
```

Key concepts:
- Each process has its own **kernel stack** (used when in Ring 0).
- `fork()` creates a child by cloning the parent's PCB and page directory.
- `switch_context()` saves the old process's ESP, loads the new process's ESP, and switches CR3.
- The TSS `esp0` field is updated to point to the new process's kernel stack top.

### Phase 2 — ELF Loader + User Space
**Goal:** Load a program from memory and run it in Ring 3.

Files to add:
```
proc/elf.c/.h       — Parse ELF32 header, load PT_LOAD segments, set entry point
user/crt0.asm       — User-space C runtime startup (_start calls main, then SYS_EXIT)
user/libc/          — Minimal libc with syscall wrappers
```

Key concept: `exec()` loads an ELF binary into a new address space, then does `IRET` with `CS = GDT_USER_CODE | 3` to jump to Ring 3. The CPU enforces privilege separation from that point.

### Phase 3 — Virtual File System
**Goal:** Unified file access API (open/read/write/close).

Files to add:
```
fs/vfs.c/.h    — VFS abstraction: vnode_t, fs_ops_t, mount table
fs/initrd.c/.h — Read-only RAM disk from USTAR (tar) format
fs/fd.c/.h     — Per-process file descriptor table
drivers/devfs.c/.h — /dev filesystem (VGA, keyboard, null, zero)
```

Key concept: `vnode_t` is the kernel's abstract representation of a file or directory. Each filesystem (initrd, devfs, tmpfs) implements the `fs_ops_t` function pointer table (`read`, `write`, `lookup`, `readdir`, etc.).

### Phase 4 — IPC (Pipes + Signals)
**Goal:** Processes can communicate.

Files to add:
```
ipc/pipe.c/.h   — Anonymous pipes (4 KiB ring buffer, blocking read/write)
proc/signal.c/.h — POSIX signals (kill(), signal(), SIGKILL, SIGSEGV)
```

### Phase 5 — Shell with Pipes and Redirection
**Goal:** A usable interactive shell.

Files to add:
```
user/shell/shell.cpp    — fork+exec command parsing
user/shell/builtins.cpp — cd, ls, ps, kill, echo, cat
```

Shell features: `cmd1 | cmd2`, `cmd > file`, `cmd < file`, `cmd &` (background).

---

## Common Errors and Fixes

### Triple fault on boot (QEMU restarts immediately)
- The kernel crashed before or during early init.
- Run with `make debug` and GDB to see where it stopped.
- Common causes:
  - Multiboot2 header not first in the binary (check `linker.ld`)
  - Stack not set up before calling C functions
  - Page fault before paging is properly configured

### `i686-elf-gcc: command not found`
The cross-compiler is not in your PATH.
```bash
export PATH="$PATH:$HOME/opt/cross-i686/bin"
# Add to ~/.bashrc to make it permanent
```

### `grub-mkrescue: command not found`
```bash
sudo apt-get install grub-pc-bin grub-common xorriso mtools
```

### `undefined reference to _kernel_end`
The `_kernel_end` symbol is defined in `linker.ld`. If the linker doesn't find it, the linker script path is wrong. Check `LDFLAGS := -T linker.ld` in the Makefile.

### `Error: junk at end of line` (NASM)
NASM is strict about syntax. Common causes:
- Extra spaces or tab characters in unexpected places
- Wrong `bits 32` directive
- Mixing Intel and AT&T syntax

### Screen shows garbage / no output
VGA buffer might not be identity-mapped. Check `vmm_init()` maps the first 4 MiB before paging is enabled.

### Keyboard input not working
Check that:
1. `idt_install()` is called before `keyboard_init()`.
2. IRQ1 is not masked: the PIC OCW1 writes `0x00` (all unmasked) at the end of `idt_install()`.
3. STI (enable interrupts) is called after `keyboard_init()`.

---

## Useful QEMU Commands

```bash
# Normal run (VGA window + serial to terminal)
qemu-system-i386 -cdrom build/mykernel.iso -m 128M -serial stdio

# No window (serial output only — good for headless servers)
qemu-system-i386 -cdrom build/mykernel.iso -m 128M -nographic

# More RAM
qemu-system-i386 -cdrom build/mykernel.iso -m 256M -serial stdio

# With GDB (paused at start, waiting for connection)
qemu-system-i386 -cdrom build/mykernel.iso -m 128M -serial stdio -s -S

# Log ALL interrupts to a file (very verbose, for debugging IDT)
qemu-system-i386 -cdrom build/mykernel.iso -m 128M -serial stdio \
  -d int -D /tmp/qemu-ints.log

# Enable KVM hardware acceleration (Linux host only, much faster)
qemu-system-i386 -cdrom build/mykernel.iso -m 128M -serial stdio -enable-kvm
```

---

## Useful GDB Commands for Kernel Debugging

```bash
# Connect to QEMU's GDB stub
target remote localhost:1234

# Set a breakpoint at a C function
break kmain
break pmm_init
break isr_handler

# Set a breakpoint at a specific source line
break mm/pmm.c:45

# View source around the current instruction
list

# Print a variable
print free_frames
print *frame               # dereference interrupt_frame_t pointer
print/x frame->eip         # print as hexadecimal

# Examine memory
x/4x 0xB8000              # 4 words at VGA buffer
x/16b 0x100000            # 16 bytes at kernel load address
x/s 0x100200              # null-terminated string at address

# Inspect all CPU registers
info registers

# Call stack
backtrace

# Single-step (one source line at a time)
next       # step OVER function calls
step       # step INTO function calls

# Single-step one ASSEMBLY instruction
nexti      # over
stepi      # into

# See assembly at current location
disassemble $pc
disassemble kmain

# Continue until next breakpoint
continue

# Watch a variable for changes (triggers on every write)
watch free_frames

# Reload symbols if you rebuild the kernel
symbol-file build/kernel.elf
```

---

## Conclusion

You now have a working kernel skeleton that:
- Boots on real hardware (or QEMU) via GRUB2
- Manages physical memory (4 KiB pages via bitmap)
- Manages virtual memory (two-level x86 paging)
- Handles CPU exceptions and hardware interrupts
- Provides a kernel heap (kmalloc/kfree)
- Outputs to VGA screen and serial port
- Reads keyboard input via PS/2 IRQ

The next steps (Phases 1–5) add multitasking, user-space programs, files, pipes, and a proper shell. Each phase is a logical extension of the foundation built here.

Happy kernel hacking!
