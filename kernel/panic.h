#ifndef PANIC_H
#define PANIC_H

/*
 * kernel/panic.h — Kernel panic declarations
 *
 * KERNEL PANIC is the kernel's equivalent of a fatal error. When the kernel
 * encounters a condition it cannot recover from (corrupt data structures,
 * hardware failure, programming bug) it calls kpanic() to:
 *   1. Print a descriptive error message with the file and line number.
 *   2. Dump CPU registers for debugging.
 *   3. Halt the CPU forever (CLI + HLT).
 *
 * The PANIC() macro automatically inserts file and line info.
 */

#include "../lib/printf.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Low-level panic: print msg then halt */
void kpanic(const char *file, int line, const char *fmt, ...);

#ifdef __cplusplus
}
#endif

/* Convenience macro — use this instead of calling kpanic() directly */
#define PANIC(fmt, ...) kpanic(__FILE__, __LINE__, fmt, ##__VA_ARGS__)

/* Assertion macro — panics if condition is false */
#define ASSERT(cond) \
    do { if (!(cond)) PANIC("Assertion failed: " #cond); } while(0)

#endif /* PANIC_H */
