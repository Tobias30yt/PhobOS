#ifndef KEYBOARD_H
#define KEYBOARD_H
#include <stdint.h>
#define KEY_UP 0x100
#define KEY_DOWN 0x101
#define KEY_LEFT 0x102
#define KEY_RIGHT 0x103
#define KEY_DELETE 0x104
#define KEY_HOME 0x105
#define KEY_END 0x106
#define KEY_INSERT 0x107
#define KEY_PAGEUP 0x108
#define KEY_PAGEDOWN 0x109
#define KEY_OPEN_TERMINAL 0x110
#define KEY_OPEN_EXPLORER 0x111
#define KEY_WINDOW_CLOSE 0x112
#define KEY_FOCUS_NEXT 0x113
#define KEY_OPEN_MEDIA_PLAYER 0x114
#define KEY_OPEN_MENU 0x115
#define KEY_BROWSER_ADDRESS 0x116
#define KEY_OPEN_BROWSER 0x117
#define KEY_NEW_FILE 0x118
#define KEY_NEW_FOLDER 0x119
#define KEY_SAVE 0x11a
#define KEY_WINDOW_SNAP_LEFT 0x11b
#define KEY_WINDOW_SNAP_RIGHT 0x11c
#define KEY_WINDOW_MAXIMIZE 0x11d
#define KEY_WINDOW_RESTORE 0x11e
#define KEY_SHOW_DESKTOP 0x11f
#define KEY_OPEN_MONITOR 0x120
#define KEY_SCREENSHOT 0x121
void keyboard_init(void);
void keyboard_handler(void);
int keyboard_has_key(void);
uint16_t keyboard_getchar(void);
int keyboard_take_diagnostics_toggle(void);
#endif
