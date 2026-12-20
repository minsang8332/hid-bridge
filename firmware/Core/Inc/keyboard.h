#pragma once
#include <stdint.h>

/* Modifier mask followed by a single keyboard usage (USB HID page 0x07). */
typedef struct { uint8_t modifiers, usage; } KeyStroke;
int Keyboard_Parse(const char *text, KeyStroke *out);
KeyStroke Keyboard_Report(KeyStroke key, unsigned step);
