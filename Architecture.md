# MiniKernel — Architecture Document

> Target: x86-32 (IA-32), C17 + C++17, cross-compiled with GCC i686-elf toolchain.

---

## Table of Contents

1. [Overview](#1-overview)
2. [Directory Layout](#2-directory-layout)
3. [High-Level Design (HLD)](#3-high-level-design-hld)
   - 3.1 Subsystem Map
   - 3.2 Boot Sequence
   - 3.3 Privilege Rings
   - 3.4 Inter-Subsystem Dependencies
4. [Low-Level Design (LLD)](#4-low-level-design-lld)
   - 4.1 Boot & Multiboot
   - 4.2 GDT / IDT / TSS
   - 4.3 Physical Memory Manager (PMM)
   - 4.4 Virtual Memory Manager (VMM) & Paging
   - 4.5 Kernel Heap (kmalloc / kfree)
   - 4.6 Interrupt & Exception Handling
   - 4.7 Process & Thread Management
   - 4.8 Scheduler
   - 4.9 System Call Interface
   - 4.10 Virtual File System (VFS)
   - 4.11 InitRD / RAM Disk
   - 4.12 Device Driver Framework
   - 4.13 Timer (PIT)
   - 4.14 Keyboard Driver
   - 4.15 Serial / VGA Console
   - 4.16 IPC (Pipes & Signals)
   - 4.17 User-space & ELF Loader
   - 4.18 Shell
5. [Data Structures Reference](#5-data-structures-reference)
6. [Memory Map](#6-memory-map)
7. [Build & Boot Pipeline](#7-build--boot-pipeline)
8. [Phased Roadmap](#8-phased-roadmap)

---

## 1. Overview

MiniKernel is a monolithic, preemptive kernel targeting x86-32, inspired by Linux 0.01 and OSDev wiki practices. The goal is a system that can:

- Boot via GRUB2 (Multiboot2 spec)
- Manage physical and virtual memory with paging
- Schedule multiple processes with round-robin preemption
- Provide POSIX-like syscalls (`fork`, `exec`, `read`, `write`, `wait`, `exit`)
- Mount a simple read/write file system from a RAM disk
- Run a minimal interactive shell in user space

**Language split:**
| Layer | Language |
|---|---|
| Boot stub, ISR trampolines, context switch | Assembly (NASM) |
| Core kernel (PMM, VMM, scheduler, VFS, drivers) | C17 |
| C++ wrappers, data structures, shell utilities | C++17 |

---

## 2. Directory Layout

```
my-kernel/
├── boot/
│   ├── boot.asm          # Multiboot2 header + entry point
│   └── gdt.asm           # GDT flush, TSS flush stubs
├── kernel/
│   ├── main.cpp          # kmain() — kernel entry after boot.asm
│   ├── panic.c           # KERNEL PANIC handler
│   └── klog.c            # Early serial/VGA logging
├── arch/x86/
│   ├── gdt.c / gdt.h
│   ├── idt.c / idt.h
│   ├── tss.c / tss.h
│   ├── isr.asm           # 256 ISR trampolines
│   ├── irq.c / irq.h
│   └── cpu.h             # CPUID, CR0/CR3 helpers (inline asm)
├── mm/
│   ├── pmm.c / pmm.h     # Physical memory manager (bitmap allocator)
│   ├── vmm.c / vmm.h     # Virtual memory manager (page directory/table)
│   ├── heap.c / heap.h   # kmalloc / kfree (linked-list heap)
│   └── mmap.h            # Fixed address constants
├── proc/
│   ├── process.c / .h    # PCB, fork, exec, exit
│   ├── thread.c / .h     # Kernel threads
│   ├── scheduler.c / .h  # Round-robin + priority scheduler
│   ├── context.asm       # switch_context()
│   ├── elf.c / .h        # ELF32 loader
│   └── signal.c / .h     # POSIX signal delivery
├── fs/
│   ├── vfs.c / vfs.h     # VFS abstraction layer
│   ├── initrd.c / .h     # RAM disk (USTAR tar format)
│   ├── tmpfs.c / .h      # In-memory read/write FS
│   └── fd.c / .h         # File descriptor table
├── drivers/
│   ├── timer.c / .h      # PIT 8253 — system tick
│   ├── keyboard.c / .h   # PS/2 keyboard (IRQ1)
│   ├── vga.c / .h        # VGA text mode (80×25)
│   ├── serial.c / .h     # COM1 UART (debug output)
│   └── devfs.c / .h      # /dev virtual filesystem
├── ipc/
│   ├── pipe.c / .h       # Anonymous pipes
│   └── signal.c          # (symlinked from proc/)
├── syscall/
│   ├── syscall.c / .h    # int 0x80 dispatch table
│   └── syscall_table.h   # Syscall number definitions
├── lib/
│   ├── string.c / .h     # memcpy, strlen, etc. (no libc)
│   ├── printf.c / .h     # kprintf / sprintf
│   ├── list.h            # Intrusive doubly-linked list (C++ template)
│   └── bitmap.h          # Bitmap operations
├── user/
│   ├── crt0.asm          # User-space C runtime startup
│   ├── libc/             # Minimal libc (syscall wrappers)
│   └── shell/
│       ├── shell.cpp     # Interactive shell
│       └── builtins.cpp  # cd, ls, echo, cat, ps, kill
├── include/              # Public kernel headers
├── linker.ld             # Kernel linker script
├── Makefile
└── run.sh                # QEMU launch script
```

---

## 3. High-Level Design (HLD)

### 3.1 Subsystem Map

```
┌─────────────────────────────────────────────────────────────────┐
│                        USER SPACE (Ring 3)                      │
│   shell   │   user programs   │   libc (syscall wrappers)       │
└───────────────────────┬─────────────────────────────────────────┘
                        │  int 0x80  (syscall gate)
┌───────────────────────▼─────────────────────────────────────────┐
│                      KERNEL SPACE (Ring 0)                      │
│                                                                 │
│  ┌──────────┐  ┌──────────┐  ┌───────────┐  ┌──────────────┐  │
│  │ Syscall  │  │  Signal  │  │    IPC    │  │  ELF Loader  │  │
│  │ Dispatch │  │ Handler  │  │  (Pipes)  │  │  (exec)      │  │
│  └────┬─────┘  └────┬─────┘  └─────┬─────┘  └──────┬───────┘  │
│       │              │              │                │          │
│  ┌────▼──────────────▼──────────────▼────────────────▼──────┐  │
│  │              Process & Thread Manager                     │  │
│  │         PCB  │  fork/exit  │  wait  │  Scheduler         │  │
│  └───────────────────────────┬───────────────────────────────┘  │
│                              │ context_switch()                  │
│  ┌───────────────────────────▼───────────────────────────────┐  │
│  │                    Virtual File System                     │  │
│  │     open/read/write/close  │  mount/umount  │  dentry     │  │
│  │  ┌──────────┐  ┌────────┐  ┌──────────┐  ┌───────────┐  │  │
│  │  │  InitRD  │  │ TmpFS  │  │  DevFS   │  │  PipeFS   │  │  │
│  │  └──────────┘  └────────┘  └──────────┘  └───────────┘  │  │
│  └────────────────────────────────────────────────────────────┘  │
│                                                                 │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                  Memory Management                        │   │
│  │   PMM (bitmap)  │  VMM (paging)  │  Heap (kmalloc)       │   │
│  └──────────────────────────────────────────────────────────┘   │
│                                                                 │
│  ┌───────────────────────────────────────────────────────────┐  │
│  │                  Hardware Abstraction                      │  │
│  │  GDT │ IDT │ ISR │ IRQ │ TSS │ PIT │ PS/2 │ VGA │ UART  │  │
│  └───────────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────┘
                        │
             ┌──────────▼──────────┐
             │     x86 Hardware    │
             │  CPU  RAM  Devices  │
             └─────────────────────┘
```

### 3.2 Boot Sequence

```
BIOS/UEFI
  │
  ▼
GRUB2  ──── loads kernel ELF + initrd into RAM
  │
  ▼
boot.asm  (Multiboot2 header @ 0x100000)
  │  sets up stack, enables A20, enters protected mode
  ▼
kmain()  (kernel/main.cpp)
  ├── klog_init()          serial COM1 for early debug
  ├── gdt_install()        flat 4 GB code/data segments, Ring 0 + Ring 3
  ├── idt_install()        256 gates, all point to isr_trampolines
  ├── irq_install()        remap PIC, register default handlers
  ├── pmm_init()           parse Multiboot2 memory map → bitmap
  ├── vmm_init()           identity-map kernel, map heap region, enable CR0.PG
  ├── heap_init()          kmalloc bootstrap
  ├── timer_init(100)      PIT at 100 Hz
  ├── keyboard_init()      PS/2 IRQ1
  ├── vfs_init()           mount initrd at /, devfs at /dev, tmpfs at /tmp
  ├── process_init()       create kernel process (PID 0)
  ├── scheduler_init()
  └── spawn_init()         load /bin/init from initrd → PID 1 (user space)
      └── /bin/init forks shell
```

### 3.3 Privilege Rings

```
Ring 0 (kernel) — full CPU access, all I/O ports, interrupt flags
Ring 3 (user)   — restricted, syscall via int 0x80, no direct I/O
```

No Ring 1/2 used. TSS holds Ring-0 stack pointer for syscall/interrupt entry.

### 3.4 Inter-Subsystem Dependencies

```
Hardware ← GDT/IDT ← PMM ← VMM ← Heap
                  ↑
         Timer ───┤
         Keyboard ┤
                  └── Process ← Scheduler
                           ↑
                  Syscall ──┤
                  VFS ──────┤
                  IPC  ─────┘
```

---

## 4. Low-Level Design (LLD)

### 4.1 Boot & Multiboot

**File:** `boot/boot.asm`

```nasm
; Multiboot2 magic header at 8-byte aligned address
MAGIC    equ 0xE85250D6
ARCH     equ 0            ; i386 protected mode

section .multiboot2
align 8
header_start:
    dd MAGIC
    dd ARCH
    dd header_end - header_start
    dd -(MAGIC + ARCH + (header_end - header_start))
    ; end tag
    dw 0, 0
    dd 8
header_end:

section .bss
align 16
stack_bottom: resb 16384   ; 16 KiB kernel stack
stack_top:

section .text
global _start
_start:
    mov esp, stack_top
    push ebx               ; Multiboot2 info pointer
    push eax               ; Multiboot2 magic
    call kmain
    cli
.hang: hlt
       jmp .hang
```

**Multiboot2 info** is parsed in `pmm_init()` to extract memory map entries
(`MULTIBOOT_MEMORY_AVAILABLE`).

---

### 4.2 GDT / IDT / TSS

**File:** `arch/x86/gdt.c`

```
GDT layout (5 descriptors):
  [0] Null descriptor
  [1] Kernel Code  — base=0, limit=4GB, DPL=0, type=0x9A
  [2] Kernel Data  — base=0, limit=4GB, DPL=0, type=0x92
  [3] User Code    — base=0, limit=4GB, DPL=3, type=0xFA
  [4] User Data    — base=0, limit=4GB, DPL=3, type=0xF2
  [5] TSS          — base=&tss, limit=sizeof(tss), type=0x89
```

**TSS** (`arch/x86/tss.c`) stores `ss0 = KERNEL_DATA_SEG` and `esp0` updated on every context switch so that Ring-3 → Ring-0 transitions land on the current process's kernel stack.

**IDT** (`arch/x86/idt.c`) — 256 × 8-byte gate descriptors. Exceptions 0–31 use DPL=0 (kernel only). `int 0x80` (syscall) uses DPL=3 (user callable). Hardware IRQs mapped to 0x20–0x2F after PIC remap.

---

### 4.3 Physical Memory Manager (PMM)

**File:** `mm/pmm.c`

**Algorithm:** Bitmap allocator. One bit per 4 KiB page frame.

```c
#define PAGE_SIZE 4096

typedef struct {
    uint32_t *bitmap;      // 1 bit per frame, 1 = free
    uint32_t  total_frames;
    uint32_t  free_frames;
    uint32_t  bitmap_size; // in uint32_t words
} pmm_t;

// Public API
void     pmm_init(multiboot2_info_t *mbi);
uint32_t pmm_alloc_frame();           // returns physical address
void     pmm_free_frame(uint32_t addr);
uint32_t pmm_alloc_frames(uint32_t n); // contiguous n frames
```

**Init steps:**
1. Calculate bitmap size from highest available memory address.
2. Place bitmap at first available region after kernel `.bss` end.
3. Mark all frames used; then iterate Multiboot2 memory map and mark available ranges free.
4. Mark kernel frames and bitmap frames as used.

---

### 4.4 Virtual Memory Manager (VMM) & Paging

**File:** `mm/vmm.c`

**Data structures:**

```c
typedef uint32_t page_entry_t;   // PTE or PDE

typedef struct {
    page_entry_t entries[1024];  // one page directory (4 MB chunks)
} __attribute__((aligned(4096))) page_directory_t;

typedef struct {
    page_entry_t entries[1024];  // one page table (4 KB pages)
} __attribute__((aligned(4096))) page_table_t;
```

**PTE bit layout (IA-32):**
```
Bit 0: Present
Bit 1: Read/Write
Bit 2: User/Supervisor
Bit 7: Page Size (0 = 4KB)
Bits 12–31: Physical frame address >> 12
```

**API:**
```c
void                 vmm_init();
page_directory_t    *vmm_create_address_space();
void                 vmm_destroy_address_space(page_directory_t *pd);
void                 vmm_map_page(page_directory_t *pd, uint32_t virt,
                                  uint32_t phys, uint32_t flags);
void                 vmm_unmap_page(page_directory_t *pd, uint32_t virt);
uint32_t             vmm_get_physical(page_directory_t *pd, uint32_t virt);
void                 vmm_switch(page_directory_t *pd); // load CR3
```

**Kernel is identity-mapped** (phys == virt) for the first 4 MB. User processes get separate page directories; kernel space is mapped into the upper half of every process address space (copy-on-switch model).

**Page fault handler** (ISR 14) checks:
- Kernel fault → PANIC
- User stack growth → allocate and map new frame
- Invalid access → deliver SIGSEGV

---

### 4.5 Kernel Heap (kmalloc / kfree)

**File:** `mm/heap.c`

**Algorithm:** Boundary-tag free list (similar to dlmalloc).

```c
typedef struct block_header {
    uint32_t            size;      // includes header; bit 0 = in-use flag
    struct block_header *prev;
    struct block_header *next;
} block_header_t;

void  heap_init(uint32_t start, uint32_t size);
void *kmalloc(size_t size);
void *kmalloc_aligned(size_t size);   // returns 4KB-aligned block
void  kfree(void *ptr);
void *krealloc(void *ptr, size_t size);
```

Heap grows by calling `vmm_map_page` + `pmm_alloc_frame` on demand up to a compile-time `HEAP_MAX` (default 64 MiB).

---

### 4.6 Interrupt & Exception Handling

**File:** `arch/x86/isr.asm`, `arch/x86/irq.c`

Each of the 256 ISR trampolines pushes a common interrupt frame and calls `isr_handler()` or `irq_handler()`.

```c
typedef struct {
    // pushed by isr.asm (pusha)
    uint32_t edi, esi, ebp, esp_dummy;
    uint32_t ebx, edx, ecx, eax;
    // pushed by trampoline
    uint32_t int_no;
    uint32_t err_code;
    // pushed by CPU on interrupt
    uint32_t eip, cs, eflags;
    uint32_t user_esp, user_ss;   // only on privilege change
} interrupt_frame_t;
```

**IRQ dispatch table:**
```c
typedef void (*irq_handler_t)(interrupt_frame_t *);
irq_handler_t irq_handlers[16];

void irq_register(uint8_t irq, irq_handler_t handler);
void irq_unregister(uint8_t irq);
```

After handler returns, PIC EOI (0x20) is sent. Spurious IRQ 7/15 are detected and ignored.

---

### 4.7 Process & Thread Management

**File:** `proc/process.c`

```c
#define PROC_RUNNING   0
#define PROC_READY     1
#define PROC_BLOCKED   2
#define PROC_ZOMBIE    3

typedef struct process {
    uint32_t          pid;
    uint32_t          ppid;
    int               state;
    uint32_t          exit_code;

    page_directory_t *page_dir;      // virtual address space

    // Kernel stack (used during syscalls / interrupts)
    uint32_t          kstack_top;
    uint8_t           kstack[8192];  // 8 KiB kernel stack per process

    // Saved register state (populated by context_switch)
    uint32_t          esp;           // saved kernel ESP
    uint32_t          eip;           // saved kernel EIP (via switch)

    // File descriptor table
    fd_entry_t       *fds[MAX_FDS];  // MAX_FDS = 256

    // Signal state
    uint32_t          pending_signals;
    sigaction_t       signal_handlers[32];

    // Scheduling metadata
    uint32_t          priority;      // 0 = highest
    uint32_t          time_slice;    // ticks remaining
    uint64_t          total_ticks;

    // Process list linkage
    struct process   *next;
    struct process   *prev;

    char              name[64];
} process_t;
```

**fork()** implementation:
1. Allocate new `process_t`, copy PCB fields.
2. Clone page directory (copy-on-write or full copy for simplicity Phase 1).
3. Copy kernel stack; fix saved ESP to point to child's stack.
4. Child returns 0 from syscall; parent returns child PID.

---

### 4.8 Scheduler

**File:** `proc/scheduler.c`

**Algorithm Phase 1:** Round-robin with fixed time slice (10 ms @ 100 Hz PIT = 1 tick).

**Algorithm Phase 2:** Multi-level feedback queue (MLFQ) with 3 priority queues.

```c
typedef struct {
    process_t *head;   // circular doubly linked list per priority
    process_t *tail;
} run_queue_t;

run_queue_t run_queues[3];  // 0 = high, 1 = normal, 2 = idle

void scheduler_tick(interrupt_frame_t *frame);  // called from PIT IRQ
void scheduler_yield();                          // voluntary
void scheduler_block(process_t *proc);
void scheduler_unblock(process_t *proc);
void scheduler_add(process_t *proc);
void scheduler_remove(process_t *proc);
```

**Context switch** (`arch/x86/context.asm`):
```nasm
; switch_context(uint32_t *old_esp, uint32_t new_esp, uint32_t new_cr3)
switch_context:
    push ebp
    push ebx
    push esi
    push edi
    mov  eax, [esp+20]        ; old_esp
    mov  [eax], esp           ; save current ESP
    mov  ecx, [esp+28]        ; new_cr3
    mov  cr3, ecx             ; switch address space
    mov  esp, [esp+24]        ; load new ESP
    pop  edi
    pop  esi
    pop  ebx
    pop  ebp
    ret
```

TSS `esp0` is updated to point to the new process's kernel stack before return to user space.

---

### 4.9 System Call Interface

**File:** `syscall/syscall.c`

Invoked via `int 0x80`. Convention: `eax` = syscall number, `ebx/ecx/edx/esi/edi` = args. Return value in `eax`.

```c
// syscall_table.h
#define SYS_EXIT    1
#define SYS_FORK    2
#define SYS_READ    3
#define SYS_WRITE   4
#define SYS_OPEN    5
#define SYS_CLOSE   6
#define SYS_WAITPID 7
#define SYS_EXEC    8
#define SYS_GETPID  9
#define SYS_SBRK    10
#define SYS_KILL    11
#define SYS_SIGNAL  12
#define SYS_PIPE    13
#define SYS_DUP2    14
#define SYS_STAT    15
#define SYS_LSEEK   16
#define SYS_MKDIR   17
#define SYS_READDIR 18
#define SYS_UNLINK  19
#define SYS_SLEEP   20

typedef int32_t (*syscall_fn_t)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
extern syscall_fn_t syscall_table[NR_SYSCALLS];
```

The ISR handler for `int 0x80` validates `eax < NR_SYSCALLS`, dispatches to the handler, copies the return value back into `frame->eax`, then checks for pending signals before returning to user space.

---

### 4.10 Virtual File System (VFS)

**File:** `fs/vfs.c`

Inspired by Linux VFS. Every filesystem registers a set of operations.

```c
typedef struct vnode {
    uint32_t        ino;
    uint32_t        type;      // VFS_FILE, VFS_DIR, VFS_DEV, VFS_PIPE
    uint32_t        size;
    uint32_t        ref_count;
    struct fs_ops  *ops;
    void           *private;   // fs-specific data
    struct vnode   *parent;
    char            name[256];
} vnode_t;

typedef struct fs_ops {
    int  (*read)   (vnode_t *, uint8_t *buf, size_t off, size_t len);
    int  (*write)  (vnode_t *, const uint8_t *buf, size_t off, size_t len);
    int  (*lookup) (vnode_t *dir, const char *name, vnode_t **out);
    int  (*create) (vnode_t *dir, const char *name, uint32_t type);
    int  (*unlink) (vnode_t *dir, const char *name);
    int  (*readdir)(vnode_t *dir, uint32_t idx, dirent_t *out);
    int  (*stat)   (vnode_t *, stat_t *out);
} fs_ops_t;

typedef struct mount {
    char      path[256];
    vnode_t  *root;
    struct mount *next;
} mount_t;

// Global mount table
void     vfs_init();
int      vfs_mount(const char *path, vnode_t *root);
vnode_t *vfs_resolve(const char *path);     // path → vnode (follows mounts)
int      vfs_open(const char *path, int flags, vnode_t **out);
```

File descriptors (`fs/fd.c`) wrap vnodes with per-process offset and flags.

---

### 4.11 InitRD / RAM Disk

**File:** `fs/initrd.c`

Format: USTAR (POSIX tar) — easy to create with `tar -c`.

GRUB2 loads the initrd and places its address + size in the Multiboot2 info struct. The kernel passes these to `initrd_init()`, which builds an in-memory vnode tree by parsing USTAR headers. All files are read-only references into the RAM image — no copying.

```c
void     initrd_init(uint32_t addr, uint32_t size);
vnode_t *initrd_root();
```

---

### 4.12 Device Driver Framework

**File:** `drivers/devfs.c`

Devices are registered as vnodes under `/dev` with `type = VFS_DEV`.

```c
typedef struct device {
    char       name[32];
    uint32_t   major;
    uint32_t   minor;
    fs_ops_t  *ops;
} device_t;

void device_register(device_t *dev);   // creates /dev/<name>
```

Standard devices:
| `/dev/` | Description |
|---|---|
| `tty0` | VGA text console |
| `com1` | Serial UART (debug) |
| `kbd` | Keyboard raw input |
| `null` | Discards writes, returns EOF |
| `zero` | Returns zero bytes |

---

### 4.13 Timer (PIT)

**File:** `drivers/timer.c`

Programs the Intel 8253/8254 PIT channel 0 to generate IRQ0 at a configured frequency.

```c
void timer_init(uint32_t hz);          // sets divisor = 1193182 / hz
uint64_t timer_ticks();                // monotonic tick counter
void timer_sleep(uint32_t ms);        // blocks current process N ms
```

The IRQ0 handler increments a global tick counter and calls `scheduler_tick()`.

---

### 4.14 Keyboard Driver

**File:** `drivers/keyboard.c`

Handles IRQ1 (PS/2 keyboard). Reads scan code from port `0x60`, translates via scancode→ASCII table (including shift/ctrl), and pushes into a 256-byte ring buffer. `/dev/kbd` read() drains this buffer; blocks if empty (process added to wait queue).

```c
typedef struct {
    uint8_t  buf[256];
    uint8_t  head, tail;
    process_t *wait_queue;
} kbd_state_t;
```

---

### 4.15 Serial / VGA Console

**`drivers/serial.c`** — writes characters to COM1 (port 0x3F8) for QEMU `-serial stdio` output. Used for `kprintf` in early boot and debug.

**`drivers/vga.c`** — manages the VGA text buffer at `0xB8000` (80×25, 2 bytes per cell: char + attribute). Implements scrolling and cursor movement via CRTC ports `0x3D4/0x3D5`.

```c
void vga_putchar(char c, uint8_t color);
void vga_clear();
void vga_set_color(uint8_t fg, uint8_t bg);
void kprintf(const char *fmt, ...);     // routes to VGA + serial
```

---

### 4.16 IPC (Pipes & Signals)

**`ipc/pipe.c`** — anonymous pipes backed by a 4 KiB kernel ring buffer. `pipe()` syscall returns two file descriptors (read end, write end). Write blocks when buffer full; read blocks when buffer empty. Implemented as VFS vnodes with `type = VFS_PIPE`.

```c
typedef struct pipe {
    uint8_t    buf[4096];
    uint32_t   head, tail, size;
    process_t *read_wait;
    process_t *write_wait;
    uint32_t   readers, writers;  // ref counts for SIGPIPE/EOF
} pipe_t;
```

**`proc/signal.c`** — 32 POSIX signals. `kill()` syscall sets bit in `pending_signals`. Signal delivery happens on return from every syscall / interrupt. Default actions: SIGKILL/SIGSEGV → terminate; SIGSTOP → block; SIGCONT → unblock.

---

### 4.17 User-space & ELF Loader

**File:** `proc/elf.c`

Loads ELF32 executables from VFS into a new address space.

```c
int elf_load(const char *path, process_t *proc, uint32_t *entry_out);
```

Steps:
1. Open file via VFS, read ELF header, validate magic `0x7F 'E' 'L' 'F'`.
2. Iterate `PT_LOAD` program headers; for each: allocate virtual pages, map them, copy segment data.
3. Allocate user stack at `0xBFFFF000` (8 pages, growing down).
4. Set `entry_out = ehdr.e_entry`.
5. `exec()` switches to user mode via `iret` to Ring 3 with `cs = USER_CODE_SEG | 3`, `eflags.IF = 1`.

**User CRT** (`user/crt0.asm`):
```nasm
global _start
_start:
    call main
    mov  eax, SYS_EXIT
    mov  ebx, eax       ; main() return value
    int  0x80
```

---

### 4.18 Shell

**File:** `user/shell/shell.cpp`

Minimal POSIX-ish shell written in C++17.

```
Features:
  - Command parsing (argv[])
  - PATH lookup (/bin)
  - fork + exec + waitpid
  - I/O redirection: > < >>
  - Pipes: cmd1 | cmd2
  - Background jobs: cmd &
  - Built-ins: cd, pwd, ls, cat, echo, ps, kill, exit, help
```

**Built-in: `ps`** — reads `/proc` virtual FS (or iterates scheduler list via syscall).

---

## 5. Data Structures Reference

| Structure | File | Purpose |
|---|---|---|
| `pmm_t` | `mm/pmm.h` | Physical frame bitmap |
| `page_directory_t` | `mm/vmm.h` | CR3-loaded page directory |
| `block_header_t` | `mm/heap.h` | Heap free list node |
| `process_t` | `proc/process.h` | Process Control Block |
| `interrupt_frame_t` | `arch/x86/idt.h` | Saved register state on interrupt |
| `vnode_t` | `fs/vfs.h` | VFS inode abstraction |
| `mount_t` | `fs/vfs.h` | Mounted filesystem entry |
| `fd_entry_t` | `fs/fd.h` | Per-process file descriptor |
| `pipe_t` | `ipc/pipe.h` | Anonymous pipe ring buffer |
| `device_t` | `drivers/devfs.h` | Device registration entry |
| `kbd_state_t` | `drivers/keyboard.h` | Keyboard ring buffer + wait queue |

---

## 6. Memory Map

```
Physical Memory Layout (typical 128 MiB machine):
┌─────────────────────┬────────────────┬────────────────────────────────┐
│ Address Range       │ Size           │ Contents                       │
├─────────────────────┼────────────────┼────────────────────────────────┤
│ 0x00000000–0x000003FF│ 1 KiB          │ IVT (real mode, not used)      │
│ 0x00000400–0x000004FF│ 256 B          │ BIOS Data Area                 │
│ 0x00001000–0x0009FFFF│ ~636 KiB       │ Usable (PMM managed)           │
│ 0x000A0000–0x000BFFFF│ 128 KiB        │ VGA VRAM                       │
│ 0x000C0000–0x000FFFFF│ 256 KiB        │ BIOS ROM / mapped              │
│ 0x00100000           │               │ Kernel load address (1 MiB)    │
│ 0x00100000–0x003FFFFF│ ~3 MiB         │ Kernel code + data + BSS       │
│ 0x00400000–0x007FFFFF│ 4 MiB          │ PMM bitmap + initial heap      │
│ 0x00800000–0x05FFFFFF│ ~88 MiB        │ Kernel heap (dynamic, up to 64M│
│ 0x06000000–0x07FFFFFF│ 32 MiB         │ InitRD image                   │
│ 0x08000000–end        │ remaining      │ PMM-managed user frames        │
└─────────────────────┴────────────────┴────────────────────────────────┘

Virtual Address Space per Process (4 GiB):
┌─────────────────────┬────────────────────────────────────────────────┐
│ 0x00000000–0x0FFFFFFF│ User code + data + BSS (ELF segments)         │
│ 0x10000000–0xBFEFFFFF│ User heap (sbrk grows up)                     │
│ 0xBFF00000–0xBFFFFFFF│ User stack (grows down, 1 MiB max)            │
│ 0xC0000000–0xFFFFFFFF│ Kernel space (mapped in every pd, Ring 0 only)│
└─────────────────────┴────────────────────────────────────────────────┘
```

---

## 7. Build & Boot Pipeline

```
┌──────────┐    ┌──────────────────────────┐    ┌────────────────────┐
│  Source   │    │     Cross Compiler        │    │   Output Artifacts │
│  C / C++  │───▶│  i686-elf-gcc / g++       │───▶│  kernel.elf        │
│  NASM asm │    │  i686-elf-ld (linker.ld) │    │  initrd.tar        │
└──────────┘    └──────────────────────────┘    └────────┬───────────┘
                                                          │
                                              ┌───────────▼────────────┐
                                              │  grub-mkrescue          │
                                              │  iso/boot/kernel.elf   │
                                              │  iso/boot/initrd.tar   │
                                              │  → mykernel.iso        │
                                              └───────────┬────────────┘
                                                          │
                                              ┌───────────▼────────────┐
                                              │  QEMU                   │
                                              │  -cdrom mykernel.iso   │
                                              │  -m 128M               │
                                              │  -serial stdio         │
                                              └────────────────────────┘
```

**Toolchain prerequisites:**
```bash
# Ubuntu / Debian
sudo apt install build-essential nasm grub-pc-bin grub-common \
                 xorriso mtools qemu-system-x86

# Build cross-compiler (binutils 2.41 + gcc 13.2 targeting i686-elf)
# Follow osdev.org/GCC_Cross-Compiler
```

**linker.ld key sections:**
```
ENTRY(_start)
. = 0x00100000;
.text   : { boot/boot.o(.text) *(.text) }
.rodata : { *(.rodata) }
.data   : { *(.data) }
.bss    : { *(.bss) *(COMMON) }
_kernel_end = .;
```

---

## 8. Phased Roadmap

| Phase | Milestone | Key Deliverables |
|---|---|---|
| **0** | Bare metal boot | Multiboot2 header, VGA "Hello kernel", COM1 serial log |
| **1** | Protected mode foundation | GDT, IDT, exception handlers (0–31), PIC + IRQ0 timer |
| **2** | Memory management | PMM bitmap, VMM paging, kmalloc heap, page fault handler |
| **3** | Multitasking | PCB, fork/exit/wait, round-robin scheduler, context switch |
| **4** | File system | VFS layer, InitRD (USTAR), /dev with VGA + keyboard drivers |
| **5** | System calls | int 0x80 dispatch, 20 core syscalls, user-mode ELF execution |
| **6** | IPC | Anonymous pipes, POSIX signals (kill, sigaction) |
| **7** | Shell | /bin/sh with fork+exec, pipes, redirection, built-ins |
| **8** | TmpFS + MLFQ | Writable in-memory FS, multi-level feedback queue scheduler |
| **9** | Polish | sbrk/mmap, dup2, /proc FS, basic networking (optional) |
