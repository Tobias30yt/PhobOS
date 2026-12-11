#include "keyboard.h"
#include "io.h"
#include "pic.h"
#define DATA 0x60
#define STATUS 0x64
static volatile uint8_t head, tail, toggle;
static volatile uint16_t buffer[256];
static uint8_t winl, winr, win_used;
static uint8_t ls, rs, lc, rc, la, altgr, caps, caps_pressed, extended, pause_remaining, p_consumed;
static const uint16_t keymap[128] = {
    [1] = 27,   [2] = '1',  [3] = '2',  [4] = '3',   [5] = '4',   [6] = '5',   [7] = '6',
    [8] = '7',  [9] = '8',  [10] = '9', [11] = '0',  [14] = '\b', [15] = '\t', [16] = 'q',
    [17] = 'w', [18] = 'e', [19] = 'r', [20] = 't',  [21] = 'z',  [22] = 'u',  [23] = 'i',
    [24] = 'o', [25] = 'p', [27] = '+', [28] = '\n', [30] = 'a',  [31] = 's',  [32] = 'd',
    [33] = 'f', [34] = 'g', [35] = 'h', [36] = 'j',  [37] = 'k',  [38] = 'l',  [41] = '^',
    [43] = '#', [44] = 'y', [45] = 'x', [46] = 'c',  [47] = 'v',  [48] = 'b',  [49] = 'n',
    [50] = 'm', [51] = ',', [52] = '.', [53] = '-',  [55] = '*',  [57] = ' ',  [86] = '<'};
static const uint16_t shiftmap[128] = {[2] = '!',  [3] = '"',  [5] = '$',   [6] = '%',  [7] = '&',
                                       [8] = '/',  [9] = '(',  [10] = ')',  [11] = '=', [12] = '?',
                                       [13] = '`', [27] = '*', [43] = '\'', [51] = ';', [52] = ':',
                                       [53] = '_', [86] = '>'};
static const uint16_t altgrmap[128] = {[8] = '{',   [9] = '[',  [10] = ']', [11] = '}',
                                       [12] = '\\', [16] = '@', [27] = '~', [86] = '|'};
static void push(uint16_t k) {
    uint8_t n = (uint8_t)(head + 1);
    if (n != tail) {
        buffer[head] = k;
        head = n;
    }
}
void keyboard_init(void) {
    head = tail = toggle = winl = winr = win_used = 0;
    ls = rs = lc = rc = la = altgr = caps = caps_pressed = extended = pause_remaining = p_consumed = 0;
    for (int i = 0; i < 256 && (inb(STATUS) & 1); i++)
        inb(DATA);
}
static void ext(uint8_t s) {
    switch (s) {
    case 0x5b:
        winl = 1;
        win_used = 0;
        break;
    case 0xdb:
        winl = 0;
        if (!winr && !win_used)
            push(KEY_OPEN_MENU);
        if (!winr)
            win_used = 0;
        break;
    case 0x5c:
        winr = 1;
        win_used = 0;
        break;
    case 0xdc:
        winr = 0;
        if (!winl && !win_used)
            push(KEY_OPEN_MENU);
        if (!winl)
            win_used = 0;
        break;
    case 0x1d:
        rc = 1;
        break;
    case 0x9d:
        rc = 0;
        break;
    case 0x38:
        altgr = 1;
        break;
    case 0xb8:
        altgr = 0;
        break;
    case 0x37:
        push(KEY_SCREENSHOT);
        break;
    case 0x48:
        if (winl || winr) {
            win_used = 1;
            push(KEY_WINDOW_MAXIMIZE);
        } else
            push(KEY_UP);
        break;
    case 0x50:
        if (winl || winr) {
            win_used = 1;
            push(KEY_WINDOW_RESTORE);
        } else
            push(KEY_DOWN);
        break;
    case 0x4b:
        if (winl || winr) {
            win_used = 1;
            push(KEY_WINDOW_SNAP_LEFT);
        } else
            push(KEY_LEFT);
        break;
    case 0x4d:
        if (winl || winr) {
            win_used = 1;
            push(KEY_WINDOW_SNAP_RIGHT);
        } else
            push(KEY_RIGHT);
        break;
    case 0x53:
        push(KEY_DELETE);
        break;
    case 0x47:
        push(KEY_HOME);
        break;
    case 0x4f:
        push(KEY_END);
        break;
    case 0x52:
        push(KEY_INSERT);
        break;
    case 0x49:
        push(KEY_PAGEUP);
        break;
    case 0x51:
        push(KEY_PAGEDOWN);
        break;
    case 0x1c:
        push('\n');
        break;
    case 0x35:
        push('/');
        break;
    }
}
void keyboard_handler(void) {
    uint8_t status = inb(STATUS);
    if ((status & 0x21) != 1)
        goto done;
    uint8_t s = inb(DATA);
    if (status & 0xc0)
        goto done;
    if (pause_remaining) {
        pause_remaining--;
        goto done;
    }
    if (s == 0xe1) {
        pause_remaining = 5;
        goto done;
    }
    if (s == 0xe0) {
        extended = 1;
        goto done;
    }
    if (extended) {
        extended = 0;
        ext(s);
        goto done;
    }
    switch (s) {
    case 0x2a:
        ls = 1;
        goto done;
    case 0xaa:
        ls = 0;
        goto done;
    case 0x36:
        rs = 1;
        goto done;
    case 0xb6:
        rs = 0;
        goto done;
    case 0x1d:
        lc = 1;
        goto done;
    case 0x9d:
        lc = 0;
        goto done;
    case 0x38:
        la = 1;
        goto done;
    case 0xb8:
        la = 0;
        goto done;
    case 0x3a:
        if (!caps_pressed) {
            caps ^= 1;
            caps_pressed = 1;
        }
        goto done;
    case 0xba:
        caps_pressed = 0;
        goto done;
    case 0x99:
        p_consumed = 0;
        goto done;
    case 0x19:
        if (p_consumed)
            goto done;
        if ((lc || rc) && (ls || rs)) {
            toggle ^= 1;
            p_consumed = 1;
            goto done;
        }
        break;
    }
    if (s & 0x80)
        goto done;
    if ((lc || rc) && s == 0x26) { push(KEY_BROWSER_ADDRESS); goto done; }
    if ((lc || rc) && s == 0x31) {
        push((ls || rs) ? KEY_NEW_FOLDER : KEY_NEW_FILE); goto done;
    }
    if ((lc || rc) && s == 0x1f) { push(KEY_SAVE); goto done; }
    if ((lc || rc) && (ls || rs) && s == 0x01) { push(KEY_OPEN_MONITOR); goto done; }
    if ((lc || rc) && s == 0x01) { push(KEY_OPEN_MENU); goto done; }
    if (la && s == 0x0f) { push(KEY_FOCUS_NEXT); goto done; }
    if (la && s == 0x3e) { push(KEY_WINDOW_CLOSE); goto done; }
    if (winl || winr) {
        win_used = 1;
        switch (s) {
        case 0x30:
            push(KEY_OPEN_BROWSER);
            break;
        case 0x1c:
            push(KEY_OPEN_TERMINAL);
            break;
        case 0x12:
            push(KEY_OPEN_EXPLORER);
            break;
        case 0x32:
            push(KEY_OPEN_MEDIA_PLAYER);
            break;
        case 0x10:
            push(KEY_WINDOW_CLOSE);
            break;
        case 0x0f:
            push(KEY_FOCUS_NEXT);
            break;
        case 0x20:
            push(KEY_SHOW_DESKTOP);
            break;
        }
        goto done;
    }
    uint8_t shift = ls || rs;
    uint16_t c;
    if (altgr)
        c = altgrmap[s];
    else if (shift && shiftmap[s])
        c = shiftmap[s];
    else {
        c = keymap[s];
        if (c >= 'a' && c <= 'z' && (shift ^ caps))
            c -= 32;
    }
    if (c)
        push(c);
done:
    pic_eoi(1);
}
int keyboard_has_key(void) { return head != tail; }
uint16_t keyboard_getchar(void) {
    if (head == tail)
        return 0;
    uint16_t k = buffer[tail];
    tail = (uint8_t)(tail + 1);
    return k;
}
int keyboard_take_diagnostics_toggle(void) {
    uint64_t f;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(f)::"memory", "cc");
    int p = toggle;
    toggle = 0;
    __asm__ volatile("pushq %0; popfq" ::"r"(f) : "memory", "cc");
    return p;
}
/* The CPU saved the return frame; the rest of the registers are apparently our problem. */
