/*
 * kernel/main.cpp — Kernel entry point (C++ file)
 *
 * kmain() is called from boot/boot.asm after the CPU is in 32-bit
 * protected mode and the stack is set up. This function initialises
 * every kernel subsystem in the correct dependency order.
 *
 * IMPORTANT: We cannot use global C++ objects with constructors here
 * because the C++ runtime (.init_array) is not set up. All initialisation
 * must happen through explicit function calls.
 *
 * C is used for most subsystems (avoids C++ runtime dependencies);
 * C++ is used for higher-level components (shell, data structures).
 */

/* We use C headers — wrap includes in extern "C" where needed */
extern "C" {
#include "../include/multiboot2.h"
#include "../include/stdint.h"
#include "../arch/x86/gdt.h"
#include "../arch/x86/idt.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../mm/heap.h"
#include "../drivers/vga.h"
#include "../drivers/serial.h"
#include "../drivers/timer.h"
#include "../drivers/keyboard.h"
#include "../lib/printf.h"
#include "../lib/string.h"
}

/* -------------------------------------------------------------------------
 * print_banner — display the startup banner
 * ------------------------------------------------------------------------- */
static void print_banner(void) {
    vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    kprintf("  __  __ _       _ _  __                    _ \n");
    kprintf(" |  \\/  (_)_ __ (_) |/ /___ _ __ _ __   ___| |\n");
    kprintf(" | |\\/| | | '_ \\| | ' // _ \\ '__| '_ \\ / _ \\ |\n");
    kprintf(" | |  | | | | | | | . \\  __/ |  | | | |  __/ |\n");
    kprintf(" |_|  |_|_|_| |_|_|_|\\_\\___|_|  |_| |_|\\___|_|\n");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    kprintf("\n  Mini Linux Kernel — Educational x86 OS\n");
    kprintf("  Built with love, C, C++ and lots of NASM.\n\n");
}

/* -------------------------------------------------------------------------
 * print_multiboot_info — display memory info from GRUB
 * ------------------------------------------------------------------------- */
static void print_multiboot_info(multiboot2_info_t *mbi) {
    kprintf("[BOOT] Multiboot2 info @ 0x%08x  total_size=%u\n",
            (uint32_t)mbi, mbi->total_size);

    /* Walk the tag list */
    multiboot2_tag_t *tag = (multiboot2_tag_t *)((uint8_t *)mbi + 8);
    while (tag->type != MULTIBOOT_TAG_TYPE_END) {
        if (tag->type == MULTIBOOT_TAG_TYPE_BASIC_MEMINFO) {
            multiboot2_tag_basic_meminfo_t *m =
                (multiboot2_tag_basic_meminfo_t *)tag;
            kprintf("[BOOT] Memory: lower=%u KiB, upper=%u KiB (%u MiB total)\n",
                    m->mem_lower, m->mem_upper,
                    (m->mem_lower + m->mem_upper) / 1024);
        }
        tag = (multiboot2_tag_t *)((uint8_t *)tag + ((tag->size + 7) & ~7));
    }
}

/* -------------------------------------------------------------------------
 * kmain — the C++ kernel entry point
 *
 * Parameters passed from boot.asm:
 *   magic — should equal MULTIBOOT2_BOOTLOADER_MAGIC (0x36D76289)
 *   mbi   — pointer to the Multiboot2 information structure
 * ------------------------------------------------------------------------- */
extern "C" void kmain(uint32_t magic, multiboot2_info_t *mbi) {

    /* ---- Phase 0a: Early output (before any real init) ---- */
    serial_init();  /* COM1: works immediately, no setup needed */
    vga_init();     /* VGA text buffer at 0xB8000 */

    print_banner();

    /* Verify GRUB loaded us correctly */
    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        kprintf("[BOOT] ERROR: Bad Multiboot2 magic: 0x%08x (expected 0x%08x)\n",
                magic, MULTIBOOT2_BOOTLOADER_MAGIC);
        kprintf("[BOOT] Was this kernel booted by a Multiboot2-compliant loader?\n");
        __asm__ volatile ("cli; hlt");
        for(;;);
    }

    kprintf("[BOOT] Multiboot2 magic OK (0x%08x)\n", magic);
    print_multiboot_info(mbi);

    /* ---- Phase 0b: CPU descriptor tables ---- */
    kprintf("\n[INIT] Setting up GDT...\n");
    gdt_install();
    kprintf("[INIT] GDT installed (kernel/user code+data + TSS)\n");

    kprintf("[INIT] Setting up IDT + PIC...\n");
    idt_install();
    kprintf("[INIT] IDT installed (256 vectors, PIC remapped to 0x20-0x2F)\n");

    /* ---- Phase 1: Memory management ---- */
    kprintf("\n[INIT] Initialising Physical Memory Manager...\n");
    pmm_init(mbi);

    kprintf("[INIT] Initialising Virtual Memory Manager (paging)...\n");
    vmm_init();

    kprintf("[INIT] Initialising kernel heap...\n");
    heap_init(HEAP_START, 4 * 1024 * 1024);   /* 4 MiB initial heap */

    /* ---- Phase 2: Hardware drivers ---- */
    kprintf("\n[INIT] Starting PIT timer at 100 Hz...\n");
    timer_init(100);

    kprintf("[INIT] Starting PS/2 keyboard driver...\n");
    keyboard_init();

    /* ---- Enable interrupts ---- */
    kprintf("\n[INIT] Enabling interrupts (STI)...\n");
    __asm__ volatile ("sti");
    kprintf("[INIT] Interrupts enabled.\n");

    /* ---- System ready ---- */
    vga_set_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    kprintf("\n=== MiniKernel booted successfully! ===\n");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    kprintf("\nKernel heap test:\n");
    void *p1 = kmalloc(64);
    void *p2 = kmalloc(128);
    kprintf("  kmalloc(64)  = %p\n", p1);
    kprintf("  kmalloc(128) = %p\n", p2);
    kfree(p1);
    kfree(p2);
    heap_dump();

    kprintf("\nUptime: %u ms\n", timer_ms());

    /* ---- Interactive echo loop (Phase 0 shell placeholder) ---- */
    vga_set_color(VGA_COLOR_YELLOW, VGA_COLOR_BLACK);
    kprintf("\n[SHELL] Basic echo shell (type and press Enter):\n");
    kprintf("minikernel> ");
    vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);

    /* Simple echo: read characters from keyboard, print them back */
    char line[256];
    int  pos = 0;

    while (1) {
        char c = keyboard_getchar();

        if (c == '\n') {
            /* Process the line */
            line[pos] = '\0';
            kprintf("\n");

            if (pos > 0) {
                if (memcmp(line, "uptime", 6) == 0) {
                    kprintf("Uptime: %u ms  (%u ticks)\n",
                            timer_ms(), (uint32_t)timer_ticks());
                } else if (memcmp(line, "heap", 4) == 0) {
                    heap_dump();
                } else if (memcmp(line, "help", 4) == 0) {
                    kprintf("Commands: uptime  heap  help  clear\n");
                } else if (memcmp(line, "clear", 5) == 0) {
                    vga_clear();
                } else {
                    kprintf("Unknown command: '%s'\n", line);
                    kprintf("Type 'help' for available commands.\n");
                }
            }

            pos = 0;
            vga_set_color(VGA_COLOR_YELLOW, VGA_COLOR_BLACK);
            kprintf("minikernel> ");
            vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);
        } else if (c == '\b') {
            /* Backspace */
            if (pos > 0) {
                pos--;
                kprintf("\b");
            }
        } else if (pos < 255) {
            line[pos++] = c;
            kprintf("%c", c);
        }
    }

    /* Should never reach here */
    __asm__ volatile ("cli; hlt");
}
