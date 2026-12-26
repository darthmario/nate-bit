/*
 * Checks the keyboard code against a simulated keyboard board: three
 * 74HC595 chips driving the columns and lights, and a 74HC165 reading the
 * rows, clocked one bit at a time as the real ones are.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>

#include "../../firmware/main/keyboard/keyboard.h"

static int failures;

#define CHECK(cond, ...)                      \
    do {                                      \
        if (!(cond)) {                        \
            printf("line %d: ", __LINE__);    \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
            failures++;                       \
        }                                     \
    } while (0)

/* every key and where it is, from hardware/keyboard/matrix.csv */
static const struct {
    int code, row, col;
} keys[] = {
    {KC_ESC, 0, 0}, {'1', 0, 1}, {'2', 0, 2}, {'3', 0, 3}, {'4', 0, 4},
    {'5', 0, 5}, {'6', 0, 6}, {'7', 0, 7}, {'8', 0, 8}, {'9', 0, 9},
    {'0', 0, 10}, {'-', 0, 11}, {'=', 0, 12}, {KC_BACKSPACE, 0, 13}, {KC_TAB, 1, 0},
    {'Q', 1, 1}, {'W', 1, 2}, {'E', 1, 3}, {'R', 1, 4}, {'T', 1, 5},
    {'Y', 1, 6}, {'U', 1, 7}, {'I', 1, 8}, {'O', 1, 9}, {'P', 1, 10},
    {'[', 1, 11}, {']', 1, 12}, {KC_BREAK, 1, 13}, {KC_CAPS, 2, 0}, {'A', 2, 1},
    {'S', 2, 2}, {'D', 2, 3}, {'F', 2, 4}, {'G', 2, 5}, {'H', 2, 6},
    {'J', 2, 7}, {'K', 2, 8}, {'L', 2, 9}, {';', 2, 10}, {'\'', 2, 11},
    {KC_ENTER, 2, 13}, {KC_SHIFT, 3, 0}, {'Z', 3, 1}, {'X', 3, 2}, {'C', 3, 3},
    {'V', 3, 4}, {'B', 3, 5}, {'N', 3, 6}, {'M', 3, 7}, {',', 3, 8},
    {'.', 3, 9}, {'/', 3, 10}, {KC_SHIFT, 3, 11}, {KC_UP, 3, 12}, {KC_END, 3, 13},
    {KC_CTRL, 4, 0}, {KC_ALT, 4, 1}, {KC_FN, 4, 2}, {' ', 4, 6}, {KC_INS, 4, 9},
    {KC_DEL, 4, 10}, {KC_LEFT, 4, 11}, {KC_DOWN, 4, 12}, {KC_RIGHT, 4, 13}, {KC_START, 5, 9},
    {KC_SELECT, 5, 10}, {KC_OPTION, 5, 12}, {KC_HELP, 5, 13},
};
#define NKEYS ((int)(sizeof keys / sizeof keys[0]))

/* ---- the simulated board ---- */

static bool plugged = true;
static bool down[KBD_ROWS][KBD_COLS];
static uint32_t shift595, latch595 = 0xffffff;
static uint8_t shift165;

static uint32_t board_transfer(void *ctx, uint32_t word) {
    uint32_t back = 0;
    for (int i = 23; i >= 0; i--) {
        back = back << 1 | (shift165 >> 7);
        shift165 = (uint8_t)(shift165 << 1);
        shift595 = (shift595 << 1 | (word >> i & 1)) & 0xffffff;
    }
    /* LATCH low loads the rows for the old column, high shows the new one */
    uint8_t rows = 0x3f;
    for (int r = 0; r < KBD_ROWS; r++)
        for (int c = 0; c < KBD_COLS; c++)
            if (down[r][c] && !(latch595 >> c & 1)) rows &= (uint8_t) ~(1u << r);
    shift165 = 0x80 | rows;
    latch595 = shift595;
    return plugged ? back : 0;
}

/* ---- what was typed ---- */

static int got[256], ngot, nrepeat;
static Keyboard k;

static void on_key(void *ctx, int code, bool repeat) {
    if (ngot < 256) got[ngot++] = code;
    if (repeat) nrepeat++;
}

static void scans(int n) {
    while (n--) kbd_scan(&k);
}

static void set(int code, bool on) {
    for (int i = 0; i < NKEYS; i++)
        if (keys[i].code == code) {
            down[keys[i].row][keys[i].col] = on;
            return;
        }
    CHECK(false, "no key with code %d", code);
}

static void fresh(void) {
    memset(down, 0, sizeof down);
    plugged = true;
    kbd_init(&k, board_transfer, on_key, NULL);
    scans(5);
    ngot = nrepeat = 0;
}

static void tap(int code) {
    set(code, true);
    scans(10);
    set(code, false);
    scans(10);
}

/* press code with these held (0 = none); returns what was typed, or -1 */
static int chord(int mod1, int mod2, int code) {
    ngot = 0;
    if (mod1) set(mod1, true);
    if (mod2) set(mod2, true);
    tap(code);
    if (mod1) set(mod1, false);
    if (mod2) set(mod2, false);
    scans(10);
    return ngot == 1 ? got[0] : -1;
}

static void test_every_key(void) {
    fresh();
    CHECK(k.connected, "keyboard not found");
    for (int i = 0; i < NKEYS; i++) {
        ngot = 0;
        down[keys[i].row][keys[i].col] = true;
        scans(10);
        for (int j = 0; j < NKEYS; j++)
            CHECK(kbd_held(&k, keys[j].code) == (keys[j].code == keys[i].code), "key %d: KEY(%d) is wrong",
                  keys[i].code, keys[j].code);
        down[keys[i].row][keys[i].col] = false;
        scans(10);
        int want = keys[i].code;
        /* the test presses CAPS on its way, so later letters are capitals */
        if (want >= 'A' && want <= 'Z' && !k.caps) want += 32;
        if (want >= KC_SHIFT) CHECK(ngot == 0, "key %d typed something", keys[i].code);
        else CHECK(ngot == 1 && got[0] == want, "key %d typed %d keys, first %d", keys[i].code, ngot, got[0]);
        CHECK(!kbd_held(&k, keys[i].code), "key %d stuck", keys[i].code);
    }
    /* everything at once: every key still seen, for games */
    for (int i = 0; i < NKEYS; i++) down[keys[i].row][keys[i].col] = true;
    scans(10);
    for (int i = 0; i < NKEYS; i++) CHECK(kbd_held(&k, keys[i].code), "key %d lost in a crowd", keys[i].code);
}

static void test_symbols(void) {
    fresh();
    const char *plain = "1234567890-=[];',./", *shifted = "!@#$%^&*()_+{}:\"<>?";
    for (int i = 0; plain[i]; i++) CHECK(chord(KC_SHIFT, 0, plain[i]) == shifted[i], "SHIFT %c", plain[i]);
    CHECK(chord(KC_FN, 0, KC_ESC) == '`', "FN+ESC");
    CHECK(chord(KC_FN, KC_SHIFT, KC_ESC) == '~', "FN+SHIFT+ESC");
    CHECK(chord(KC_FN, 0, '/') == '\\', "FN+/");
    CHECK(chord(KC_FN, KC_SHIFT, '/') == '|', "FN+SHIFT+/");
    CHECK(chord(KC_CTRL, 0, 'C') == KC_BREAK, "CTRL+C");
    CHECK(chord(KC_SHIFT, 0, 'A') == 'A', "SHIFT+A");
    CHECK(chord(KC_SHIFT, 0, ' ') == ' ', "SHIFT+space");
    down[3][11] = true; /* the right SHIFT */
    CHECK(chord(0, 0, 'A') == 'A', "right SHIFT+A");
    set(KC_SHIFT, true); /* both, then let go of one */
    scans(10);
    down[3][11] = false;
    scans(10);
    CHECK(kbd_held(&k, KC_SHIFT), "letting go of one SHIFT let go of both");
    set(KC_SHIFT, false);
    scans(10);

    tap(KC_CAPS);
    CHECK(chord(0, 0, 'A') == 'A', "CAPS A");
    CHECK(chord(KC_SHIFT, 0, 'A') == 'a', "CAPS SHIFT+A");
    CHECK(chord(0, 0, '1') == '1', "CAPS 1");
    tap(KC_CAPS);
    CHECK(chord(0, 0, 'A') == 'a', "CAPS off");
}

static void test_bounce_and_repeat(void) {
    fresh();
    /* contacts chatter for 6 ms going down and coming up */
    for (int i = 0; i < 3; i++) {
        set('A', i % 2 == 0);
        scans(1);
    }
    set('A', true);
    scans(10);
    set('A', false);
    scans(1);
    set('A', true);
    scans(1);
    set('A', false);
    scans(10);
    CHECK(ngot == 1, "a bouncing key typed %d times", ngot);

    ngot = 0;
    set('A', true);
    scans(1000 / KBD_SCAN_MS); /* one second: 400 ms, then every 50 */
    set('A', false);
    scans(500 / KBD_SCAN_MS);
    CHECK(ngot >= 12 && ngot <= 14 && nrepeat == ngot - 1, "a held key typed %d times", ngot);

    int once[] = {KC_ESC, KC_BREAK, KC_ENTER, KC_START, KC_HELP};
    for (int i = 0; i < 5; i++) {
        ngot = 0;
        set(once[i], true);
        scans(1000 / KBD_SCAN_MS);
        set(once[i], false);
        scans(10);
        CHECK(ngot == 1, "key %d repeated", once[i]);
    }
}

static void test_joystick(void) {
    fresh();
    set(KC_UP, true);
    set(KC_LEFT, true);
    set(' ', true);
    scans(10);
    CHECK(kbd_joy(&k) == (1 | 4 | 16), "joystick bits are %d", kbd_joy(&k));
}

static void test_cable(void) {
    fresh();
    set('A', true);
    scans(10);
    plugged = false;
    scans(1);
    CHECK(k.connected && kbd_held(&k, 'A'), "one bad scan shouldn't matter");
    scans(10);
    CHECK(!k.connected && !kbd_held(&k, 'A'), "A stuck down after the cable came out");
    set('A', false);
    plugged = true;
    scans(10);
    CHECK(k.connected, "not found again");
    CHECK(chord(0, 0, 'B') == 'b', "B after plugging back in");

    k.lights = 0xa1;
    scans(1);
    CHECK(latch595 >> 16 == 0xa1, "lights show %x", (unsigned)(latch595 >> 16));
}

int main(void) {
    test_every_key();
    test_symbols();
    test_bounce_and_repeat();
    test_joystick();
    test_cable();
    if (failures) {
        printf("keyboard test: %d FAILED\n", failures);
        return 1;
    }
    printf("keyboard test passed\n");
    return 0;
}
