#include "keyboard.h"
#include <assert.h>
#include <stdio.h>

static void check(const char *text, int mask, int usage)
{
    KeyStroke key = {0};
    assert(Keyboard_Parse(text, &key));
    assert(key.modifiers == mask && key.usage == usage);
    unsigned combo = mask && usage;
    for (unsigned i = 0; i < (combo ? 4u : 2u); ++i) {
        KeyStroke r = Keyboard_Report(key, i);
        assert(r.modifiers == (i < (combo ? 3u : 1u) ? mask : 0));
        assert(r.usage == (i == combo ? usage : 0));
    }
}
int main(void)
{
    char key[2] = {0};
    for (char c = 'A'; c <= 'Z'; ++c) { key[0] = c; check(key, 0, c - 'A' + 4); }
    for (char c = '0'; c <= '9'; ++c) { key[0] = c; check(key, 0, c == '0' ? 39 : 29 + c - '0'); }
    check("ALT+TAB", 4, 43);
    check("CTRL+SHIFT+ESC", 3, 41);
    check("RALT+F12", 64, 69);
    check("WIN+LEFT", 8, 80);
    check("SHIFT", 2, 0);
    check("KP_0", 0, 98);
    check("SHIFT+SLASH", 2, 56);
    const char *bad[] = {"", "CTRL+", "CTRL+LCTRL+A", "A+B", "A+SHIFT", "F13", "+A", "ALT++TAB"};
    KeyStroke out;
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) assert(!Keyboard_Parse(bad[i], &out));
    puts("Keyboard parser and report sequence tests passed");
}
