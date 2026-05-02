#ifndef PRINTF_H
#define PRINTF_H

/*
 * lib/printf.h — Kernel printf declarations
 *
 * kprintf() is the kernel's primary output function. It formats a string
 * and sends it to both the VGA text console AND the COM1 serial port
 * (so you can see output in QEMU's terminal even before VGA is working).
 *
 * Supported format specifiers:
 *   %d / %i   — signed decimal integer
 *   %u        — unsigned decimal integer
 *   %x / %X   — hexadecimal (lowercase / uppercase)
 *   %o        — octal
 *   %b        — binary
 *   %p        — pointer (0x-prefixed hex)
 *   %c        — single character
 *   %s        — null-terminated string
 *   %%        — literal percent sign
 *   Width     — e.g. %08x prints 8 hex digits zero-padded
 */

#include "../include/stdint.h"
#include <stdarg.h>     /* GCC provides this even in freestanding mode */

#ifdef __cplusplus
extern "C" {
#endif

/* Main kernel print function — outputs to VGA + serial */
void kprintf(const char *fmt, ...);

/* Write to an in-memory buffer (like sprintf) */
int  ksprintf(char *buf, const char *fmt, ...);

/* va_list variant — used internally and by panic() */
void kvprintf(const char *fmt, va_list args);

#ifdef __cplusplus
}
#endif

#endif /* PRINTF_H */
