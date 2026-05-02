#ifndef KEYBOARD_H
#define KEYBOARD_H

/*
 * drivers/keyboard.h — PS/2 keyboard driver declarations
 *
 * The PS/2 keyboard controller sends a "scan code" to the CPU via IRQ1
 * every time a key is pressed or released. Scan codes are NOT ASCII:
 *   - Key press: scan code byte (e.g. 0x1E = 'A' pressed)
 *   - Key release: 0xF0 followed by the same scan code
 *
 * This driver translates PS/2 Set 1 scan codes to ASCII characters and
 * buffers them in a ring buffer. Consumer code (shell, readline) calls
 * keyboard_getchar() to read the next character.
 */

#include "../include/stdint.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise the keyboard driver (registers IRQ1 handler) */
void keyboard_init(void);

/* Read one ASCII character from the keyboard buffer (blocks if empty) */
char keyboard_getchar(void);

/* Non-blocking: return 1 if a character is waiting in the buffer */
int  keyboard_available(void);

#ifdef __cplusplus
}
#endif

#endif /* KEYBOARD_H */
