/*
 * linker.ld — Kernel linker script
 *
 * This script tells the GNU linker (ld) how to combine all object files
 * into the final kernel ELF binary.
 *
 * Key decisions:
 *
 * 1. ENTRY(_start)
 *    The ELF entry point is the _start symbol from boot/boot.asm.
 *    GRUB jumps to this address when it hands over control.
 *
 * 2. Load address 0x00100000 (1 MiB)
 *    The first 1 MiB of RAM contains the BIOS, VGA buffer, and real-mode
 *    interrupt vector table. GRUB loads the kernel above this — at 1 MiB.
 *    This is a universal convention for i386 kernels.
 *
 * 3. Section order:
 *    - .multiboot2 first — GRUB scans the FIRST 32 KiB for the magic header.
 *      If it's buried deep in .text the scan might miss it.
 *    - .text (code) — follows immediately.
 *    - .rodata (read-only data: string literals, const arrays).
 *    - .data (initialised global/static variables).
 *    - .bss (zero-initialised variables) — NOT stored in the ELF file,
 *      just describes how much space to reserve. GRUB zeroes it for us.
 *
 * 4. _kernel_end
 *    The PMM places its bitmap right after _kernel_end. We need this symbol
 *    so pmm_init() knows where to start the bitmap.
 */

ENTRY(_start)

SECTIONS {
    /* Start at 1 MiB physical / virtual (identity-mapped by the boot page table) */
    . = 0x00100000;

    /* The Multiboot2 header MUST be in the first 32 KiB of the file.
     * Putting it first guarantees GRUB finds it immediately. */
    .multiboot2 : {
        *(.multiboot2)
    }

    /* Executable code */
    .text ALIGN(4096) : {
        *(.text)
        *(.text.*)
    }

    /* Read-only data: string literals, vtables, const arrays */
    .rodata ALIGN(4096) : {
        *(.rodata)
        *(.rodata.*)
    }

    /* Initialised data: global variables with non-zero initial values */
    .data ALIGN(4096) : {
        *(.data)
        *(.data.*)
    }

    /*
     * Uninitialised data (zero-filled by GRUB / boot stub).
     * The COMMON section holds uninitialised global variables declared
     * WITHOUT explicit initialisation (e.g. `int x;` at file scope).
     */
    .bss ALIGN(4096) : {
        *(COMMON)
        *(.bss)
        *(.bss.*)
    }

    /*
     * _kernel_end marks the byte immediately after the kernel BSS.
     * The PMM places its bitmap here (page-aligned, so we align up).
     */
    _kernel_end = ALIGN(4096);
}
