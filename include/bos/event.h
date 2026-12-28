/* Keyboard and mouse events, as returned by BOS_SYS_GET_EVENT. Plain C.
 * The numbers are part of the ABI: only add new ones at the end. */
#pragma once
#include <stdint.h>

/* bos_event.type */
#define BOS_EVENT_KEY_DOWN    1     /* repeats while a key is held */
#define BOS_EVENT_KEY_UP      2
#define BOS_EVENT_MOUSE_MOVE  3
#define BOS_EVENT_MOUSE_DOWN  4     /* see `button` */
#define BOS_EVENT_MOUSE_UP    5
#define BOS_EVENT_MOUSE_WHEEL 6     /* see `wheel` */

/* bos_event.key */
#define BOS_KEY_NONE       0        /* a key we don't know */
#define BOS_KEY_CHAR       1        /* printable: see `ch` */
#define BOS_KEY_ENTER      2
#define BOS_KEY_BACKSPACE  3
#define BOS_KEY_TAB        4
#define BOS_KEY_ESCAPE     5
#define BOS_KEY_UP         6
#define BOS_KEY_DOWN       7
#define BOS_KEY_LEFT       8
#define BOS_KEY_RIGHT      9
#define BOS_KEY_HOME      10
#define BOS_KEY_END       11
#define BOS_KEY_PAGE_UP   12
#define BOS_KEY_PAGE_DOWN 13
#define BOS_KEY_INSERT    14
#define BOS_KEY_DELETE    15
#define BOS_KEY_SHIFT     16
#define BOS_KEY_CTRL      17
#define BOS_KEY_ALT       18
#define BOS_KEY_CAPS_LOCK 19
#define BOS_KEY_NUM_LOCK  20
#define BOS_KEY_F1        21        /* F2 = BOS_KEY_F1 + 1 ... F12 = BOS_KEY_F1 + 11 */
#define BOS_KEY_ALT_GR    33        /* right Alt, in a layout that has AltGr */

/* bos_event.modifiers */
#define BOS_MOD_SHIFT 1
#define BOS_MOD_CTRL  2
#define BOS_MOD_ALT   4
#define BOS_MOD_ALT_GR 8            /* AltGr is not Alt: it types characters */

/* bos_event.button and .buttons */
#define BOS_BUTTON_LEFT   1
#define BOS_BUTTON_RIGHT  2
#define BOS_BUTTON_MIDDLE 4

struct bos_event {
    uint32_t type;
    /* key events */
    uint16_t key;
    char     ch;            /* `codepoint` if it is ASCII, else 0 */
    uint8_t  modifiers;     /* BOS_MOD_... bits; key events only */
    /* valid in every event */
    int32_t  x, y;          /* mouse pointer, always on the screen */
    uint8_t  buttons;       /* all buttons held down now, BOS_BUTTON_... bits */
    /* mouse button and wheel events */
    uint8_t  button;        /* the one that changed */
    int8_t   wheel;         /* steps; positive = away from the user */
    uint8_t  reserved;
    /* key events */
    uint32_t codepoint;     /* for BOS_KEY_CHAR: the Unicode character, as the keyboard
                               layout makes it (Shift, AltGr, Caps Lock, dead keys); else 0 */
};
