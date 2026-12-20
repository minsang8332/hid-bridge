#include "keyboard.h"
#include <string.h>

typedef struct { const char *name; uint8_t code; } Entry;
static const Entry modifiers[] = {
    {"CTRL",1}, {"SHIFT",2}, {"ALT",4}, {"WIN",8},
    {"LCTRL",1}, {"LSHIFT",2}, {"LALT",4}, {"LWIN",8},
    {"RCTRL",16}, {"RSHIFT",32}, {"RALT",64}, {"RWIN",128}
};
static const Entry keys[] = {
    {"ENTER",40}, {"ESC",41}, {"BACKSPACE",42}, {"TAB",43}, {"SPACE",44},
    {"MINUS",45}, {"EQUAL",46}, {"LBRACKET",47}, {"RBRACKET",48},
    {"BACKSLASH",49}, {"SEMICOLON",51}, {"APOSTROPHE",52}, {"GRAVE",53},
    {"COMMA",54}, {"PERIOD",55}, {"SLASH",56}, {"CAPSLOCK",57},
    {"PRINTSCREEN",70}, {"SCROLLLOCK",71}, {"PAUSE",72}, {"INSERT",73},
    {"HOME",74}, {"PAGEUP",75}, {"DELETE",76}, {"END",77}, {"PAGEDOWN",78},
    {"RIGHT",79}, {"LEFT",80}, {"DOWN",81}, {"UP",82}, {"NUMLOCK",83},
    {"KP_DIVIDE",84}, {"KP_MULTIPLY",85}, {"KP_MINUS",86}, {"KP_PLUS",87},
    {"KP_ENTER",88}, {"KP_PERIOD",99}, {"MENU",101}
};

static uint8_t lookup(const Entry *table, size_t count, const char *s, size_t n)
{
    for (size_t i = 0; i < count; ++i)
        if (strlen(table[i].name) == n && !memcmp(table[i].name, s, n))
            return table[i].code;
    return 0;
}

static uint8_t usage(const char *s, size_t n)
{
    if (n == 1 && *s >= 'A' && *s <= 'Z') return 4 + *s - 'A';
    if (n == 1 && *s >= '0' && *s <= '9') return *s == '0' ? 39 : 30 + *s - '1';
    if (n == 2 && s[0] == 'F' && s[1] >= '1' && s[1] <= '9') return 58 + s[1] - '1';
    if (n == 3 && s[0] == 'F' && s[1] == '1' && s[2] >= '0' && s[2] <= '2')
        return 67 + s[2] - '0';
    if (n == 4 && !memcmp(s, "KP_", 3) && s[3] >= '0' && s[3] <= '9')
        return s[3] == '0' ? 98 : 89 + s[3] - '1';
    return lookup(keys, sizeof keys / sizeof *keys, s, n);
}

int Keyboard_Parse(const char *text, KeyStroke *out)
{
    KeyStroke key = {0};
    for (;;) {
        const char *plus = strchr(text, '+');
        size_t n = plus ? (size_t)(plus - text) : strlen(text);
        if (!n) return 0;
        uint8_t bit = lookup(modifiers, sizeof modifiers / sizeof *modifiers, text, n);
        if (bit) {
            if (key.modifiers & bit) return 0;
            key.modifiers |= bit;
        } else {
            if (plus || !(key.usage = usage(text, n))) return 0;
        }
        if (!plus) break;
        text = plus + 1;
    }
    *out = key;
    return 1;
}

/* For shortcuts the modifier must be down before the key and released last. */
KeyStroke Keyboard_Report(KeyStroke key, unsigned step)
{
    if (key.modifiers && key.usage) {
        if (step == 1) return key;
        if (step == 0 || step == 2) return (KeyStroke){key.modifiers, 0};
    } else if (!step) return key;
    return (KeyStroke){0};
}
