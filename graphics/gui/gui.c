#include "gui.h"
#include "cursor.h"
#include "desktop.h"
#include "desktop_apps.h"
#include "diagnostics.h"
#include "framebuffer.h"
#include "keyboard.h"
#include "mouse.h"
#include "network.h"
#include "screenshot.h"
#include "taskbar.h"
#include "window.h"
#include <stdio.h>

void gui_run_app(int app) {
    MouseState m = mouse_get_state();
    int x = m.x, y = m.y, pressed = m.buttons & MOUSE_LEFT;
    uint32_t wheel = m.wheel;
    window_reset();
    if (app) window_open(app);
    framebuffer_begin();
    desktop_draw();
    window_draw();
    taskbar_hover(x, y);
    taskbar_draw();
    cursor_draw(x, y);
    framebuffer_present();
    for (;;) {
        ph_net_poll();
        diagnostics_update();
        int redraw = window_poll();
        while (keyboard_has_key()) {
            unsigned key = keyboard_getchar();
            if (key == 27) {
                if (window_menu_is_open()) {
                    window_menu();
                    redraw = 1;
                    continue;
                }
                if (window_key(key)) {
                    redraw = 1;
                    continue;
                }
                window_reset();
                return;
            }
            if (key == KEY_OPEN_MENU) {
                window_menu();
                redraw = 1;
                continue;
            }
            if (key == KEY_FOCUS_NEXT) {
                if (window_menu_is_open())
                    window_menu();
                window_cycle();
                redraw = 1;
                continue;
            }
            if (key == KEY_SHOW_DESKTOP) {
                if (window_menu_is_open())
                    window_menu();
                window_show_desktop();
                redraw = 1;
                continue;
            }
            if (key == KEY_OPEN_MONITOR) {
                window_open(APP_MONITOR);
                redraw = 1;
                continue;
            }
            if (key == KEY_WINDOW_CLOSE) {
                window_close();
                redraw = 1;
                continue;
            }
            if (key == KEY_SCREENSHOT) {
                char path[16];
                if (screenshot_save_auto(path, sizeof(path)) == 0) {
                    char message[48];
                    snprintf(message, sizeof(message), "Screenshot saved: %s", path);
                    window_notify(message);
                } else {
                    window_notify("Screenshot failed");
                }
                redraw = 1;
                continue;
            }
            if (window_key(key)) {
                redraw = 1;
                continue;
            }
            if (key == KEY_UP)
                redraw |= window_scroll(-1);
            if (key == KEY_DOWN)
                redraw |= window_scroll(1);
            if (key == KEY_PAGEUP)
                redraw |= window_scroll(-10);
            if (key == KEY_PAGEDOWN)
                redraw |= window_scroll(10);
            if (key == KEY_OPEN_TERMINAL) {
                window_open(1);
                redraw = 1;
            }
            if (key == KEY_OPEN_EXPLORER) {
                window_open(2);
                redraw = 1;
            }
            if (key == KEY_OPEN_MEDIA_PLAYER) {
                window_open(4);
                redraw = 1;
            }
            if (key == KEY_OPEN_BROWSER) { window_open(5); redraw = 1; }
        }
        m = mouse_get_state();
        int32_t wheel_delta = (int32_t)(m.wheel - wheel);
        wheel = m.wheel;
        redraw |= window_wheel(m.x, m.y, wheel_delta);
        int click = (m.buttons & MOUSE_LEFT) && !pressed;
        pressed = m.buttons & MOUSE_LEFT;
        int hover = taskbar_hover(m.x, m.y);
        if (click && taskbar_selected() == 0) {
            window_menu();
            redraw = 1;
        } else if (click && taskbar_selected() > 0) {
            window_toggle(taskbar_selected());
            redraw = 1;
        } else if (click && taskbar_clock_hit(m.x, m.y)) {
            window_open(APP_CLOCK);
            redraw = 1;
        } else
            redraw |= window_pointer(m.x, m.y, pressed, click);
        if (redraw || hover || m.x != x || m.y != y) {
            framebuffer_begin();
            if (redraw) {
                desktop_draw_region(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
                window_draw();
            } else {
                desktop_draw_region(x, y, CURSOR_WIDTH, CURSOR_HEIGHT);
                window_draw_region(x, y, CURSOR_WIDTH, CURSOR_HEIGHT);
            }
            if (hover)
                taskbar_draw();
            cursor_draw(m.x, m.y);
            framebuffer_present();
            x = m.x;
            y = m.y;
        }
        __asm__ volatile("sti; hlt" ::: "memory");
    }
}
void gui_run(void) { gui_run_app(0); }
/* The easy path was tempting; the correct path brought paperwork. */
