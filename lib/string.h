#ifndef STRING_H
#define STRING_H

/*
 * lib/string.h — Kernel string / memory utility declarations
 *
 * We cannot use the standard C library (<string.h>) in a freestanding
 * kernel. This header provides our own implementations of the most
 * commonly needed functions.
 */

#include "../include/stdint.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Memory functions ---- */
void  *memset (void *dest, int val, size_t n);          /* fill n bytes with val */
void  *memcpy (void *dest, const void *src, size_t n);  /* copy n bytes src→dest */
void  *memmove(void *dest, const void *src, size_t n);  /* overlap-safe copy */
int    memcmp (const void *a, const void *b, size_t n); /* compare n bytes */

/* ---- String functions ---- */
size_t strlen (const char *s);
char  *strcpy (char *dest, const char *src);
char  *strncpy(char *dest, const char *src, size_t n);
int    strcmp (const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
char  *strcat (char *dest, const char *src);
char  *strchr (const char *s, int c);
char  *strrchr(const char *s, int c);

/* ---- Conversion helpers ---- */
int    itoa(int value, char *buf, int base);    /* integer → string */
int    utoa(uint32_t value, char *buf, int base); /* unsigned → string */

#ifdef __cplusplus
}
#endif

#endif /* STRING_H */
