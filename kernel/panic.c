/*
 * kernel/panic.c — Kernel panic handler
 */

#include "panic.h"
#include "../drivers/vga.h"
#include <stdarg.h>

void kpanic(const char *file, int line, const char *fmt, ...) {
    /* Change screen to red-on-black to make the panic visible */
    vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_RED);

    kprintf("\n\n");
    kprintf("======================================================\n");
    kprintf("              *** KERNEL PANIC ***                    \n");
    kprintf("======================================================\n");
    kprintf("Location: %s : %d\n", file, line);
    kprintf("Reason:   ");

    va_list args;
    va_start(args, fmt);
    kvprintf(fmt, args);
    va_end(args);

    kprintf("\n\nSystem halted. Please reset.\n");

    /* Disable interrupts and halt the CPU forever */
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
