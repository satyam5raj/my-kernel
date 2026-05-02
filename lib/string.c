/*
 * lib/string.c — Kernel string and memory utility implementations
 *
 * All functions here operate directly on raw memory. There is no
 * libc available in the kernel, so we implement everything ourselves.
 */

#include "string.h"

/* ==========================================================================
 * Memory functions
 * ========================================================================== */

/*
 * memset — fill `n` bytes starting at `dest` with the byte value `val`.
 * Returns `dest` so callers can use it in expressions.
 * Used constantly: zeroing BSS, clearing page tables, etc.
 */
void *memset(void *dest, int val, size_t n) {
    uint8_t *ptr = (uint8_t *)dest;
    while (n--) {
        *ptr++ = (uint8_t)val;
    }
    return dest;
}

/*
 * memcpy — copy `n` bytes from `src` to `dest`.
 * IMPORTANT: The source and destination must NOT overlap. Use memmove()
 * if they might. Overlapping memcpy is undefined behaviour.
 */
void *memcpy(void *dest, const void *src, size_t n) {
    uint8_t       *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) {
        *d++ = *s++;
    }
    return dest;
}

/*
 * memmove — overlap-safe copy.
 * If src < dest and the regions overlap, we must copy backwards to avoid
 * corrupting data we haven't read yet.
 */
void *memmove(void *dest, const void *src, size_t n) {
    uint8_t       *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;

    if (d < s) {
        /* Copy forwards — safe when dest is before src */
        while (n--) *d++ = *s++;
    } else {
        /* Copy backwards — safe when dest is after src (or they're equal) */
        d += n;
        s += n;
        while (n--) *--d = *--s;
    }
    return dest;
}

/*
 * memcmp — compare `n` bytes of `a` and `b`.
 * Returns: 0 if equal, <0 if a < b, >0 if a > b.
 */
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    while (n--) {
        if (*pa != *pb) return (int)*pa - (int)*pb;
        pa++;
        pb++;
    }
    return 0;
}

/* ==========================================================================
 * String functions
 * ========================================================================== */

/*
 * strlen — return number of characters before the null terminator.
 */
size_t strlen(const char *s) {
    size_t len = 0;
    while (*s++) len++;
    return len;
}

/*
 * strcpy — copy string from `src` to `dest` including null terminator.
 * Caller must ensure `dest` is large enough.
 */
char *strcpy(char *dest, const char *src) {
    char *ret = dest;
    while ((*dest++ = *src++));
    return ret;
}

/*
 * strncpy — copy at most `n` bytes; pad with NUL if src is shorter.
 * NOTE: if src is longer than n, the result is NOT null-terminated.
 */
char *strncpy(char *dest, const char *src, size_t n) {
    char *ret = dest;
    while (n && (*dest++ = *src++)) n--;
    while (n--) *dest++ = '\0';   /* zero-pad remainder */
    return ret;
}

/*
 * strcmp — lexicographic comparison.
 * Returns: 0 if equal, negative if a < b, positive if a > b.
 */
int strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

/*
 * strncmp — compare at most `n` characters.
 */
int strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && (*a == *b)) { a++; b++; n--; }
    if (!n) return 0;
    return (unsigned char)*a - (unsigned char)*b;
}

/*
 * strcat — append src onto the end of dest. dest must have room.
 */
char *strcat(char *dest, const char *src) {
    char *ret = dest;
    while (*dest) dest++;       /* seek to end of dest */
    while ((*dest++ = *src++)); /* append src */
    return ret;
}

/*
 * strchr — find first occurrence of character `c` in string `s`.
 * Returns pointer to the character, or NULL if not found.
 */
char *strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return (c == '\0') ? (char *)s : NULL;
}

/*
 * strrchr — find LAST occurrence of character `c` in string `s`.
 */
char *strrchr(const char *s, int c) {
    const char *last = NULL;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    return (char *)last;
}

/* ==========================================================================
 * Number-to-string conversion helpers
 * ========================================================================== */

/* Lookup table for base-N digit characters */
static const char DIGITS[] = "0123456789abcdef";

/*
 * itoa — convert signed integer `value` to string in base `base`.
 * Supports base 2–16. Returns number of characters written.
 * Buffer must be large enough (33 bytes covers base-2 32-bit int + sign + NUL).
 */
int itoa(int value, char *buf, int base) {
    if (base < 2 || base > 16) { buf[0] = '\0'; return 0; }

    char  tmp[34];
    int   i   = 0;
    int   neg = 0;
    uint32_t uval;

    if (value < 0 && base == 10) {
        neg  = 1;
        uval = (uint32_t)(-(int64_t)value); /* handle INT_MIN safely */
    } else {
        uval = (uint32_t)value;
    }

    if (uval == 0) { tmp[i++] = '0'; }
    while (uval) {
        tmp[i++] = DIGITS[uval % base];
        uval /= base;
    }
    if (neg) tmp[i++] = '-';

    /* Reverse into buf */
    int len = i;
    for (int j = 0; j < len; j++) buf[j] = tmp[len - 1 - j];
    buf[len] = '\0';
    return len;
}

/*
 * utoa — convert unsigned integer `value` to string in base `base`.
 */
int utoa(uint32_t value, char *buf, int base) {
    if (base < 2 || base > 16) { buf[0] = '\0'; return 0; }

    char tmp[34];
    int  i = 0;

    if (value == 0) { tmp[i++] = '0'; }
    while (value) {
        tmp[i++] = DIGITS[value % base];
        value /= base;
    }

    int len = i;
    for (int j = 0; j < len; j++) buf[j] = tmp[len - 1 - j];
    buf[len] = '\0';
    return len;
}
