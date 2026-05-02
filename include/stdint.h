#ifndef STDINT_H
#define STDINT_H

/*
 * include/stdint.h — Fixed-width integer types for freestanding environment
 *
 * In a freestanding (no OS, no libc) environment the compiler does NOT
 * provide <stdint.h> automatically. We define our own exact-width types
 * so the rest of the kernel can use uint32_t, int64_t, etc. safely.
 *
 * These sizes are specific to x86-32 (i686). On this platform:
 *   char  = 8 bits, short = 16 bits, int = 32 bits, long long = 64 bits.
 */

/* Signed integers */
typedef signed char        int8_t;
typedef signed short       int16_t;
typedef signed int         int32_t;
typedef signed long long   int64_t;

/* Unsigned integers */
typedef unsigned char      uint8_t;
typedef unsigned short     uint16_t;
typedef unsigned int       uint32_t;
typedef unsigned long long uint64_t;

/* Pointer-sized integers (x86-32: pointers are 32 bits) */
typedef unsigned int       uintptr_t;
typedef signed int         intptr_t;

/* Largest integer type */
typedef unsigned long long uintmax_t;
typedef signed long long   intmax_t;

/* size_t — result of sizeof operator (always unsigned, pointer-sized) */
typedef unsigned int       size_t;
typedef signed int         ssize_t;

/* NULL pointer constant */
#ifndef NULL
#define NULL ((void*)0)
#endif

/* Boolean support */
#ifndef __cplusplus
typedef int bool;
#define true  1
#define false 0
#endif

#endif /* STDINT_H */
