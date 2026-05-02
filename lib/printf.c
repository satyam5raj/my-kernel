/*
 * lib/printf.c — Kernel printf implementation
 *
 * kprintf() formats a string the same way as the standard printf() and then
 * passes each character to vga_putchar() and serial_putchar() so output
 * appears on both the screen and the QEMU serial console.
 *
 * This avoids a circular dependency: printf.c calls driver putchar functions;
 * the drivers do NOT call printf (they'd cause infinite recursion on error).
 */

#include "printf.h"
#include "string.h"
#include "../drivers/vga.h"
#include "../drivers/serial.h"
#include <stdarg.h>

/* -------------------------------------------------------------------------
 * Low-level output: send a single character to VGA + serial
 * ------------------------------------------------------------------------- */
static void kputchar(char c) {
    vga_putchar(c);       /* display on screen */
    serial_putchar(c);    /* mirror to COM1 for QEMU -serial stdio */
}

/* -------------------------------------------------------------------------
 * kputs — output a string character by character
 * ------------------------------------------------------------------------- */
static void kputs(const char *s) {
    if (!s) s = "(null)";
    while (*s) kputchar(*s++);
}

/* -------------------------------------------------------------------------
 * kprint_padded — output a string with optional zero/space padding
 *
 *   str      — the string to print
 *   width    — minimum field width (0 = no padding)
 *   zero_pad — pad with '0' instead of ' ' if true
 * ------------------------------------------------------------------------- */
static void kprint_padded(const char *str, int width, int zero_pad) {
    int len = (int)strlen(str);
    char pad = zero_pad ? '0' : ' ';

    /* Print leading padding */
    for (int i = len; i < width; i++) kputchar(pad);
    /* Print the string */
    kputs(str);
}

/* -------------------------------------------------------------------------
 * kvprintf — the core formatter (va_list version)
 *
 * This function does the actual format parsing. Both kprintf() and
 * ksprintf() are thin wrappers around this logic.
 * ------------------------------------------------------------------------- */
void kvprintf(const char *fmt, va_list args) {
    char buf[64];   /* scratch buffer for number-to-string conversion */

    while (*fmt) {
        if (*fmt != '%') {
            /* Normal character — output directly */
            kputchar(*fmt++);
            continue;
        }

        /* We hit a '%' — parse the format specifier */
        fmt++;  /* skip '%' */

        /* --- Optional: zero-pad flag --- */
        int zero_pad = 0;
        if (*fmt == '0') {
            zero_pad = 1;
            fmt++;
        }

        /* --- Optional: width field --- */
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }

        /* --- Conversion specifier --- */
        switch (*fmt) {
            case 'd':
            case 'i': {
                /* Signed decimal integer */
                int val = va_arg(args, int);
                itoa(val, buf, 10);
                kprint_padded(buf, width, zero_pad);
                break;
            }
            case 'u': {
                /* Unsigned decimal integer */
                uint32_t val = va_arg(args, uint32_t);
                utoa(val, buf, 10);
                kprint_padded(buf, width, zero_pad);
                break;
            }
            case 'x': {
                /* Unsigned hexadecimal (lowercase) */
                uint32_t val = va_arg(args, uint32_t);
                utoa(val, buf, 16);
                kprint_padded(buf, width, zero_pad);
                break;
            }
            case 'X': {
                /* Unsigned hexadecimal (uppercase) */
                uint32_t val = va_arg(args, uint32_t);
                utoa(val, buf, 16);
                /* Convert to uppercase */
                for (char *p = buf; *p; p++) {
                    if (*p >= 'a' && *p <= 'f') *p -= 32;
                }
                kprint_padded(buf, width, zero_pad);
                break;
            }
            case 'o': {
                /* Octal */
                uint32_t val = va_arg(args, uint32_t);
                utoa(val, buf, 8);
                kprint_padded(buf, width, zero_pad);
                break;
            }
            case 'b': {
                /* Binary (non-standard but useful in kernel debugging) */
                uint32_t val = va_arg(args, uint32_t);
                utoa(val, buf, 2);
                kprint_padded(buf, width, zero_pad);
                break;
            }
            case 'p': {
                /* Pointer — print as 0x<8-digit-hex> */
                uint32_t val = (uint32_t)va_arg(args, void *);
                kputs("0x");
                utoa(val, buf, 16);
                kprint_padded(buf, 8, 1);   /* always 8 digits, zero-padded */
                break;
            }
            case 'c': {
                /* Single character */
                char c = (char)va_arg(args, int);  /* char is promoted to int */
                kputchar(c);
                break;
            }
            case 's': {
                /* Null-terminated string */
                const char *s = va_arg(args, const char *);
                if (!s) s = "(null)";
                kputs(s);
                break;
            }
            case '%': {
                /* Literal percent sign */
                kputchar('%');
                break;
            }
            default: {
                /* Unknown specifier — print it literally so bugs are visible */
                kputchar('%');
                kputchar(*fmt);
                break;
            }
        }
        fmt++;
    }
}

/* -------------------------------------------------------------------------
 * kprintf — the public kernel print function
 * ------------------------------------------------------------------------- */
void kprintf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    kvprintf(fmt, args);
    va_end(args);
}

/* -------------------------------------------------------------------------
 * ksprintf — write formatted string to a buffer (no screen/serial output)
 * This is a simple implementation: we temporarily redirect kputchar to buf.
 * For simplicity we implement it separately here.
 * ------------------------------------------------------------------------- */
int ksprintf(char *buf, const char *fmt, ...) {
    /* Simple implementation: use vsnprintf-style logic */
    va_list args;
    va_start(args, fmt);

    char *start = buf;
    char  tmp[64];

    while (*fmt) {
        if (*fmt != '%') {
            *buf++ = *fmt++;
            continue;
        }
        fmt++;

        int zero_pad = 0;
        if (*fmt == '0') { zero_pad = 1; fmt++; }

        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }

        switch (*fmt) {
            case 'd': { itoa(va_arg(args, int), tmp, 10); break; }
            case 'u': { utoa(va_arg(args, uint32_t), tmp, 10); break; }
            case 'x': { utoa(va_arg(args, uint32_t), tmp, 16); break; }
            case 's': {
                const char *s = va_arg(args, const char *);
                if (!s) s = "(null)";
                while (*s) *buf++ = *s++;
                fmt++;
                continue;
            }
            case 'c': { *buf++ = (char)va_arg(args, int); fmt++; continue; }
            case '%': { *buf++ = '%'; fmt++; continue; }
            default:  { tmp[0] = '%'; tmp[1] = *fmt; tmp[2] = '\0'; break; }
        }

        /* Pad and copy tmp to buf */
        int len = (int)strlen(tmp);
        char pad = zero_pad ? '0' : ' ';
        for (int i = len; i < width; i++) *buf++ = pad;
        for (int i = 0; tmp[i]; i++) *buf++ = tmp[i];
        fmt++;
    }

    *buf = '\0';
    va_end(args);
    return (int)(buf - start);
}
