#include "console.h"
#include "calculator.h"
#include "clock_app.h"
#include "desktop_apps.h"
#include "system_monitor.h"
#include "browser.h"
#include "desktop.h"
#include "fat32.h"
#include "explorer.h"
#include "ffmpeg_port.h"
#include "framebuffer.h"
#include "gd.h"
#include "glyph_cache.h"
#include "gui_icons.h"
#include "gui_theme.h"
#include "keyboard.h"
#include "memory.h"
#include "native_runtime.h"
#include "runtime.h"
#include "shell.h"
#include "timer.h"
#include "window.h"
#include <string.h>

static struct {
    int open, ready, minimized, maximized, snapped, x, y, w, h, scroll;
    int restore_x, restore_y, restore_w, restore_h;
    GD_Output content;
} windows[DESKTOP_APP_COUNT];
static int focus = -1, drag = -1, drag_x, drag_y;
static int resize = -1, resize_x, resize_y, resize_w, resize_h;
static int title_click_app = -1;
static uint32_t title_click_tick;
static char toast[72];
static uint32_t toast_until;
static int toast_visible;
static int z_order[DESKTOP_APP_COUNT] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
static const char *names[] = {"TERMINAL.GD", "EXPLORER.GD", "SETTINGS.GD", "MEDIA.GD",
                              "BROWSER.GD", "DISKMGR.GD", "CALCULATOR", "MONITOR", "CLOCK"};
static const char *titles[] = {"Terminal", "File Explorer", "Settings", "Media Player", "Browser",
                               "Disk Manager", "Calculator", "System Monitor", "Clock"};
static FAT32DirEntry media_entries[GD_LINES - 3];
static unsigned media_entry_count;
static int media_selected = -1;
static uint32_t media_last_click;
static char media_status[GD_COLUMNS];
static char input[GD_COLUMNS];
static unsigned input_len;
static int history_index = -1;
static char draft[GD_COLUMNS];
static unsigned output_column;
static uint8_t terminal_colors[GD_LINES][GD_COLUMNS];
static uint32_t ink = 0xcccccc;
static unsigned input_cursor;
static const uint32_t terminal_palette[16] = {
    0x0c0c0c, 0x0037da, 0x13a10e, 0x3a96dd, 0xc50f1f, 0x881798, 0xc19c00, 0xcccccc,
    0x767676, 0x3b78ff, 0x16c60c, 0x61d6d6, 0xe74856, 0xb4009e, 0xf9f1a5, 0xf2f2f2};
static int menu, menu_search_active, menu_all_apps;
static char menu_search[64];
static unsigned menu_search_len;
static int settings_page;
static char browser_address[BROWSER_URL];
static unsigned browser_address_len, browser_address_cursor;
static int browser_address_active, browser_initialized, browser_address_selected;
static int calculator_pad_width(int width) {
    return width >= 720 ? 340 : width - 28;
}
static int calculator_row_height(int height) {
    int step = (height - 184) / 6;
    return step > 48 ? 48 : step < 8 ? 8 : step;
}
static void calculator_click(int x, int y, int width, int height) {
    int pad = calculator_pad_width(width), step = calculator_row_height(height);
    if (x < 14 || x >= 14 + pad || y < 152 || y >= 152 + step * 6) return;
    int row = (y - 152) / step, column = (x - 14) / (pad / 4);
    if (column > 3 || (y - 152) % step >= step - 4) return;
    if (row < 5 && (x - 14) % (pad / 4) >= pad / 4 - 4) return;
    calculator_button(row == 5 ? 20 : (unsigned)(row * 4 + column));
}
static void settings_page_click(int window, int x, int y);
static unsigned open_windows(void);

static void browser_address_sync(void) {
    const char *url = browser_url();
    unsigned n = 0;
    while (url[n] && n < sizeof(browser_address) - 1) {
        browser_address[n] = url[n];
        n++;
    }
    browser_address[n] = 0;
    browser_address_len = browser_address_cursor = n;
}
static void append(GD_Output *o, const char *s) {
    if (o == &windows[0].content) {
        if (o->count == GD_LINES)
            memmove(terminal_colors, terminal_colors + 1, (GD_LINES - 1) * GD_COLUMNS);
        memset(terminal_colors[o->count == GD_LINES ? GD_LINES - 1 : o->count], 7, GD_COLUMNS);
    }
    if (o->count == GD_LINES) {
        memmove(o->lines, o->lines + 1, (GD_LINES - 1) * GD_COLUMNS);
        o->count--;
    }
    char *d = o->lines[o->count++];
    unsigned n = 0;
    while (s[n] && n < GD_COLUMNS - 1) {
        d[n] = s[n];
        n++;
    }
    d[n] = 0;
}
static void terminal_clear(void) {
    windows[0].content.count = 0;
    output_column = 0;
    windows[0].scroll = 0;
}
static void terminal_put(char c) {
    GD_Output *o = &windows[0].content;
    if (!o->count) {
        append(o, "");
        output_column = 0;
    }
    if (c == '\r') {
        output_column = 0;
        return;
    }
    if (c == '\b') {
        if (output_column)
            o->lines[o->count - 1][--output_column] = 0;
        return;
    }
    if (c == '\t') {
        unsigned n = 4 - output_column % 4;
        while (n--)
            terminal_put(' ');
        return;
    }
    if (c == '\n') {
        append(o, "");
        output_column = 0;
        return;
    }
    if (c < 32 || c > 126)
        c = '?';
    unsigned width = (windows[0].w - 28) / 12;
    if (width < 1)
        width = 1;
    if (width >= GD_COLUMNS)
        width = GD_COLUMNS - 1;
    if (output_column >= width) {
        append(o, "");
        output_column = 0;
    }
    char *line = o->lines[o->count - 1];
    terminal_colors[o->count - 1][output_column] = console_get_color() & 15;
    line[output_column++] = c;
    line[output_column] = 0;
}
static void terminal_input(const char *s) {
    input_len = 0;
    while (s && s[input_len] && input_len < GD_COLUMNS - 1) {
        input[input_len] = s[input_len];
        input_len++;
    }
    input[input_len] = 0;
    input_cursor = input_len;
}
static void number(char *d, uint32_t v) {
    char b[10];
    unsigned n = 0;
    do {
        b[n++] = '0' + v % 10;
        v /= 10;
    } while (v);
    while (n)
        *d++ = b[--n];
    *d = 0;
}
static void explorer_update(int follow) {
    unsigned columns = windows[1].w > 40 ? (windows[1].w - 28) / 12 : 60;
    explorer_render(&windows[1].content, columns);
    int visible = (windows[1].h - 110) / 24;
    if (visible < 1) visible = 1;
    int row = explorer_selected_row();
    if (row < 0) row = explorer_cursor_row();
    int maximum = (int)windows[1].content.count - visible;
    if (maximum < 0) maximum = 0;
    if (windows[1].scroll > maximum) windows[1].scroll = maximum;
    if (follow && row >= 0) {
        if (row < windows[1].scroll) windows[1].scroll = row;
        if (row >= windows[1].scroll + visible) windows[1].scroll = row - visible + 1;
    }
}
static int media_extension(const char *name, const char *extension) {
    const char *dot = 0;
    for (const char *p = name; *p; p++)
        if (*p == '.')
            dot = p;
    if (!dot)
        return 0;
    while (*dot && *extension) {
        char a = *dot++, b = *extension++;
        if (a >= 'a' && a <= 'z')
            a -= 'a' - 'A';
        if (b >= 'a' && b <= 'z')
            b -= 'a' - 'A';
        if (a != b)
            return 0;
    }
    return !*dot && !*extension;
}
static void media_line(char *destination, const char *source) {
    unsigned i = 0;
    while (source[i] && i < GD_COLUMNS - 1) {
        destination[i] = source[i];
        i++;
    }
    destination[i] = 0;
}
static void media_status_set(const char *status) {
    media_line(media_status, status);
    if (windows[3].content.count > 2)
        media_line(windows[3].content.lines[2], media_status);
}
static void media_list_entry(const FAT32DirEntry *entry) {
    if (entry->attributes & FAT32_ATTR_DIRECTORY ||
        (!media_extension(entry->name, ".WAV") && !media_extension(entry->name, ".MP3")) ||
        media_entry_count >= GD_LINES - 3)
        return;
    media_entries[media_entry_count++] = *entry;
}
static void media_refresh(void) {
    GD_Output *content = &windows[3].content;
    media_entry_count = 0;
    media_selected = -1;
    content->count = 0;
    append(content, "Select a track; Enter or double-click to play");
    append(content, "WAV and MP3 Layer III | MP4/HEVC unavailable");
    append(content, "Ready");
    media_status_set("Ready");
    if (fat32_list_path("/", media_list_entry)) {
        content->count = 0;
        append(content, "Could not read the root folder.");
        append(content, "Check the storage device and try again.");
        windows[3].scroll = 0;
        return;
    }
    for (unsigned i = 0; i < media_entry_count; i++)
        append(content, media_entries[i].name);
    if (!media_entry_count)
        append(content, "No WAV or MP3 files found in the root folder.");
    else {
        media_selected = 0;
        media_status_set("Ready - select a track");
    }
    windows[3].scroll = 0;
}
static void media_play_selected(void) {
    if (media_selected < 0 || (unsigned)media_selected >= media_entry_count) {
        media_status_set("Select a WAV or MP3 track first.");
        return;
    }
    char path[14];
    path[0] = '/';
    unsigned path_index = 1;
    const char *name = media_entries[media_selected].name;
    while (*name && path_index < sizeof(path) - 1)
        path[path_index++] = *name++;
    path[path_index] = 0;
    int mp3 = media_extension(media_entries[media_selected].name, ".MP3");
    if (!mp3) {
        uint8_t header[4];
        int fd = ph_open(path, PH_O_RDONLY);
        int64_t count = fd < 0 ? -1 : ph_read(fd, header, sizeof(header));
        if (fd >= 0)
            ph_close(fd);
        if (count != (int64_t)sizeof(header)) {
            media_status_set("Could not read the selected file.");
            return;
        }
        if (memcmp(header, "RIFF", 4)) {
            if (!memcmp(header, "ID3", 3) ||
                (header[0] == 0xff && (header[1] & 0xe0) == 0xe0))
                mp3 = 1;
            else {
                media_status_set("Invalid or unsupported audio file.");
                return;
            }
        }
    }
    int result = mp3 ? phobos_play_mp3(path) : ffmpeg_play_wav(path);
    if (!result) {
        media_status_set("Playback complete.");
    } else if (result == -6) {
        media_status_set("Invalid or unsupported audio file.");
    } else if (result == -7 || result == -8 || result == -9) {
        media_status_set("Audio playback failed.");
    } else {
        media_status_set("Could not open or decode this file.");
    }
}
static void media_click(int row) {
    if (row < 3 || (unsigned)(row - 3) >= media_entry_count)
        return;
    int index = row - 3;
    uint32_t now = timer_get_ticks();
    int twice = media_selected == index && now - media_last_click < 500;
    media_selected = index;
    media_last_click = now;
    media_status_set("Selected - press Enter or double-click to play.");
    if (twice)
        media_play_selected();
}
static int media_key(unsigned key) {
    if (key == KEY_UP || key == KEY_DOWN) {
        if (media_entry_count) {
            if (media_selected < 0)
                media_selected = 0;
            else if (key == KEY_UP && media_selected > 0)
                media_selected--;
            else if (key == KEY_DOWN && (unsigned)(media_selected + 1) < media_entry_count)
                media_selected++;
            int row = media_selected + 3;
            int visible = (windows[3].h - 74) / 24 + 1;
            if (row < windows[3].scroll)
                windows[3].scroll = row;
            else if (row >= windows[3].scroll + visible)
                windows[3].scroll = row - visible + 1;
            media_status_set("Selected - press Enter or double-click to play.");
        }
        return 1;
    }
    if (key == 13 || key == 10 || key == ' ') {
        media_play_selected();
        return 1;
    }
    return 0;
}
static void raise_window(int app) {
    int position = -1;
    for (int i = 0; i < DESKTOP_APP_COUNT; i++)
        if (z_order[i] == app) {
            position = i;
            break;
        }
    if (position >= 0) {
        for (int i = position; i < DESKTOP_APP_COUNT - 1; i++)
            z_order[i] = z_order[i + 1];
    }
    z_order[DESKTOP_APP_COUNT - 1] = app;
    focus = app;
}

static void place_window(int app) {
    int width = SCREEN_WIDTH * 3 / 4;
    int max_width = SCREEN_WIDTH - 32;
    if (width < 420)
        width = max_width;
    if (width > max_width)
        width = max_width;
    int max_height = SCREEN_HEIGHT - TASKBAR_HEIGHT - 28;
    int height = max_height * 4 / 5;
    if (height < 260)
        height = max_height;
    windows[app].w = width;
    windows[app].h = height;
    windows[app].x = (SCREEN_WIDTH - width) / 2;
    windows[app].y = (SCREEN_HEIGHT - TASKBAR_HEIGHT - height) / 2;
    if (windows[app].y < 12)
        windows[app].y = 12;
}
void window_reset(void) {
    drag = -1;
    resize = -1;
    title_click_app = -1;
    toast[0] = 0;
    toast_visible = 0;
    for (int i = 0; i < DESKTOP_APP_COUNT; i++) {
        windows[i].open = 0;
        windows[i].minimized = 0;
        windows[i].maximized = 0;
        windows[i].snapped = 0;
    }
    focus = -1;
    menu = 0;
    menu_all_apps = 0;
    menu_search_active = 0;
    menu_search_len = 0;
    menu_search[0] = 0;
    input_len = 0;
    input_cursor = 0;
    input[0] = 0;
    history_index = -1;
    browser_address_active = 0;
}
void window_open(int app) {
    if (app < 1 || app > DESKTOP_APP_COUNT)
        return;
    int i = app - 1;
    menu = 0;
    menu_all_apps = 0;
    menu_search_active = 0;
    if (!windows[i].ready) {
        if (i == 1)
            explorer_init();
        else if (i == 0) {
            terminal_clear();
            append(&windows[i].content, "PhobOS Terminal");
            append(&windows[i].content, "");
            history_index = -1;
        } else if (i == 2) {
            windows[i].content.count = 0;
            settings_page = 0;
        } else if (i == 3) {
            media_refresh();
        } else if (i == 4) {
            if (!browser_initialized) {
                browser_init();
                browser_initialized = 1;
            }
            const char *url = browser_url();
            if (url[0]) {
                unsigned n = 0;
                while (url[n] && n < sizeof(browser_address) - 1) {
                    browser_address[n] = url[n];
                    n++;
                }
                browser_address[n] = 0;
                browser_address_len = browser_address_cursor = n;
            } else {
                const char *start = "http://example.com/";
                memcpy(browser_address, start, strlen(start) + 1);
                browser_address_len = browser_address_cursor = strlen(start);
            }
            browser_address_active = 1;
        } else if (i == APP_CALCULATOR - 1) {
            calculator_init();
        } else if (i == APP_MONITOR - 1) {
            system_monitor_poll(&windows[i].content, 0, 1);
        } else if (i == APP_CLOCK - 1) {
            clock_init();
        } else if (gd_collect(names[i], &windows[i].content)) {
            windows[i].content.count = 1;
            const char *s = "GD load failed. Check application build.";
            char *d = windows[i].content.lines[0];
            while ((*d++ = *s++))
                ;
        }
        windows[i].ready = 1;
        windows[i].scroll = 0;
        place_window(i);
    }
    if (i == 1) explorer_update(1);
    windows[i].open = 1;
    windows[i].minimized = 0;
    if (i == APP_MONITOR - 1) system_monitor_poll(&windows[i].content, open_windows(), 1);
    if (i == APP_CLOCK - 1) clock_poll(&windows[i].content, 1);
    raise_window(i);
}
void window_toggle(int app) {
    if (app < 1 || app > DESKTOP_APP_COUNT)
        return;
    menu = 0;
    menu_all_apps = 0;
    menu_search_active = 0;
    int i = app - 1;
    if (windows[i].open) {
        if (windows[i].minimized) {
            windows[i].minimized = 0;
            raise_window(i);
        } else if (focus == i) {
            windows[i].minimized = 1;
            window_next();
        } else {
            raise_window(i);
        }
    } else {
        window_open(app);
    }
}
static unsigned open_windows(void) {
    unsigned count = 0;
    for (unsigned i = 0; i < DESKTOP_APP_COUNT; i++) if (windows[i].open) count++;
    return count;
}
int window_poll(void) {
    int changed = 0;
    int active = toast[0] && (int32_t)(toast_until - timer_get_ticks()) > 0;
    if (active != toast_visible) {
        toast_visible = active ? 1 : 0;
        changed = 1;
    }
    int loading = browser_busy();
    if (windows[APP_MONITOR - 1].open && !windows[APP_MONITOR - 1].minimized)
        changed |= system_monitor_poll(&windows[APP_MONITOR - 1].content, open_windows(), 0);
    if (windows[APP_CLOCK - 1].open && !windows[APP_CLOCK - 1].minimized)
        changed |= clock_poll(&windows[APP_CLOCK - 1].content, 0);
    if (windows[4].open && !windows[4].minimized && browser_poll()) {
        if (loading) browser_address_sync();
        browser_layout(windows[4].w - 36);
        int scroll = browser_take_scroll();
        if (scroll >= 0) windows[4].scroll = scroll / 26;
        changed = 1;
    }
    return changed;
}
void window_cycle(void) {
    for (unsigned step = 1; step <= DESKTOP_APP_COUNT; step++) {
        int next = (focus + (int)step) % DESKTOP_APP_COUNT;
        if (windows[next].open && !windows[next].minimized) { raise_window(next); return; }
    }
}
void window_next(void) {
    focus = -1;
    for (int order = DESKTOP_APP_COUNT - 1; order >= 0; order--)
        if (windows[z_order[order]].open && !windows[z_order[order]].minimized) {
            focus = z_order[order];
            return;
        }
}
static void remember_restore(int app) {
    if (!windows[app].maximized && !windows[app].snapped) {
        windows[app].restore_x = windows[app].x;
        windows[app].restore_y = windows[app].y;
        windows[app].restore_w = windows[app].w;
        windows[app].restore_h = windows[app].h;
    }
}
static void restore_window(int app) {
    windows[app].x = windows[app].restore_x;
    windows[app].y = windows[app].restore_y;
    windows[app].w = windows[app].restore_w;
    windows[app].h = windows[app].restore_h;
    windows[app].maximized = 0;
    windows[app].snapped = 0;
}
static void window_maximize(int app) {
    if (!windows[app].maximized) {
        remember_restore(app);
        windows[app].snapped = 0;
        windows[app].x = 0;
        windows[app].y = 0;
        windows[app].w = SCREEN_WIDTH;
        windows[app].h = SCREEN_HEIGHT - TASKBAR_HEIGHT;
        windows[app].maximized = 1;
    } else {
        restore_window(app);
    }
}
void window_snap(int side) {
    if (focus < 0 || (side != -1 && side != 1))
        return;
    int app = focus;
    remember_restore(app);
    int width = SCREEN_WIDTH / 2;
    windows[app].x = side < 0 ? 0 : SCREEN_WIDTH - width;
    windows[app].y = 0;
    windows[app].w = width;
    windows[app].h = SCREEN_HEIGHT - TASKBAR_HEIGHT;
    windows[app].maximized = 0;
    windows[app].snapped = 1;
}
void window_maximize_focus(void) {
    if (focus >= 0)
        window_maximize(focus);
}
void window_restore_or_minimize(void) {
    if (focus < 0)
        return;
    if (windows[focus].maximized || windows[focus].snapped)
        restore_window(focus);
    else {
        windows[focus].minimized = 1;
        window_next();
    }
}
void window_notify(const char *text) {
    if (!text)
        return;
    unsigned n = 0;
    while (text[n] && n < sizeof(toast) - 1) {
        toast[n] = text[n];
        n++;
    }
    toast[n] = 0;
    toast_until = timer_get_ticks() + 2500;
    toast_visible = 1;
}
void window_show_desktop(void) {
    int visible = 0, minimized = 0;
    for (int i = 0; i < DESKTOP_APP_COUNT; i++)
        if (windows[i].open) {
            if (windows[i].minimized)
                minimized = 1;
            else
                visible = 1;
        }
    if (visible) {
        for (int i = 0; i < DESKTOP_APP_COUNT; i++)
            if (windows[i].open)
                windows[i].minimized = 1;
        focus = -1;
        drag = -1;
        resize = -1;
    } else if (minimized) {
        for (int i = 0; i < DESKTOP_APP_COUNT; i++)
            if (windows[i].open)
                windows[i].minimized = 0;
        window_next();
    }
}
int window_is_open(int app) {
    return app >= 1 && app <= DESKTOP_APP_COUNT && windows[app - 1].open;
}
int window_is_minimized(int app) {
    return app >= 1 && app <= DESKTOP_APP_COUNT && windows[app - 1].open &&
           windows[app - 1].minimized;
}
void window_close(void) {
    drag = -1;
    resize = -1;
    if (focus < 0)
        return;
    windows[focus].open = 0;
    windows[focus].minimized = 0;
    window_next();
}
void window_focus_at(int x, int y) {
    for (int order = DESKTOP_APP_COUNT - 1; order >= 0; order--) {
        int i = z_order[order];
        if (windows[i].open && !windows[i].minimized && x >= windows[i].x &&
            x < windows[i].x + windows[i].w && y >= windows[i].y && y < windows[i].y + windows[i].h) {
            raise_window(i);
            if (y < windows[i].y + 40)
                return;
            if (i == 4 && y >= windows[i].y + 40 && y < windows[i].y + 72) {
                int local_x = x - windows[i].x;
                if (local_x < 38) {
                    browser_back();
                    browser_address_active = 0;
                    browser_address_sync();
                    windows[i].scroll = 0;
                } else if (local_x < 72) {
                    browser_forward();
                    browser_address_active = 0;
                    browser_address_sync();
                    windows[i].scroll = 0;
                } else if (local_x < 128) {
                    browser_reload();
                    browser_address_active = 0;
                    browser_address_sync();
                    windows[i].scroll = 0;
                } else {
                    browser_address_active = 1;
                    browser_address_cursor = browser_address_len;
                }
            } else if (i == 4 && y >= windows[i].y + 76) {
                browser_address_active = 0;
                if (y < windows[i].y + windows[i].h - 30 &&
                    browser_click_content(x - windows[i].x - 6, y - windows[i].y - 76,
                                          windows[i].scroll)) {
                    browser_address_sync();
                    windows[i].scroll = 0;
                }
            }
            else if (i == 1) {
                int local_x = x - windows[i].x, local_y = y - windows[i].y;
                if (local_y >= 43 && local_y < 71 && local_x >= 8) {
                    int button = (local_x - 8) / 88;
                    if (local_x < 8 + (explorer_modal() ? 2 : 4) * 88) {
                        explorer_action(explorer_modal() ? (button ? EXPLORER_CANCEL : EXPLORER_SAVE) : button);
                        windows[i].scroll = 0;
                    }
                } else if (local_y >= 76 && local_y < windows[i].h - 30) {
                    explorer_click((local_y - 76) / 24 + windows[i].scroll);
                }
                explorer_update(1);
            }
            else if (i == APP_CALCULATOR - 1)
                calculator_click(x - windows[i].x, y - windows[i].y, windows[i].w, windows[i].h);
            else if (i == 2)
                settings_page_click(i, x - windows[i].x, y - windows[i].y);
            else if (i == 3 && y >= windows[i].y + 46)
                media_click((y - windows[i].y - 46) / 24 + windows[i].scroll);
            return;
        }
    }
}
static void menu_bounds(int *x, int *y, int *w, int *h) {
    *w = SCREEN_WIDTH - 24;
    if (*w > 520)
        *w = 520;
    *h = SCREEN_HEIGHT - TASKBAR_HEIGHT - 24;
    if (*h > 560)
        *h = 560;
    *x = (SCREEN_WIDTH - *w) / 2;
    *y = SCREEN_HEIGHT - TASKBAR_HEIGHT - *h - 10;
    if (*y < 12)
        *y = 12;
}
static int menu_item_step(int height) {
    int rows = menu_all_apps ? DESKTOP_APP_COUNT : (DESKTOP_APP_COUNT + 1) / 2;
    int step = (height - 172) / rows;
    int maximum = menu_all_apps ? 44 : 74;
    return step > maximum ? maximum : step < 1 ? 1 : step;
}
static int menu_app_at(int x, int y, int left, int top, int width, int height) {
    int step = menu_item_step(height);
    int rows = menu_all_apps ? DESKTOP_APP_COUNT : (DESKTOP_APP_COUNT + 1) / 2;
    if (x < left + 18 || x >= left + width - 18 || y < top + 108 || y >= top + 108 + rows * step)
        return -1;
    int row = (y - top - 108) / step;
    int column_width = (width - 48) / 2;
    int column = menu_all_apps ? 0 : (x - left - 18) / column_width;
    if (!menu_all_apps && column > 1) return -1;
    int app = menu_all_apps ? row + 1 : row * 2 + column + 1;
    return app <= DESKTOP_APP_COUNT ? app : -1;
}
int window_pointer(int x, int y, int down, int click) {
    if (!down) {
        drag = -1;
        resize = -1;
        return 0;
    }
    if (click) {
        int menu_closed = 0;
        if (menu) {
            int left, top, width, height;
            menu_bounds(&left, &top, &width, &height);
            if (x >= left && x < left + width && y >= top && y < top + height) {
                if (y < top + 64) {
                    menu_search_active = 1;
                    menu_search_len = 0;
                    menu_search[0] = 0;
                    return 1;
                }
                if (y < top + 100 && x >= left + width - 124) {
                    menu_all_apps = !menu_all_apps;
                    return 1;
                }
                int app = menu_app_at(x, y, left, top, width, height);
                if (app > 0) {
                    menu = 0;
                    window_open(app);
                }
                return 1;
            }
            menu = 0;
            menu_search_active = 0;
            menu_closed = 1;
        }
        drag = -1;
        for (int order = DESKTOP_APP_COUNT - 1; order >= 0; order--) {
            int i = z_order[order];
            if (windows[i].open && !windows[i].minimized &&
                x >= windows[i].x && x < windows[i].x + windows[i].w &&
                y >= windows[i].y && y < windows[i].y + windows[i].h) {
                raise_window(i);
                if (y >= windows[i].y + 40 && x >= windows[i].x + windows[i].w - 20 &&
                    y >= windows[i].y + windows[i].h - 20) {
                    if (windows[i].maximized || windows[i].snapped)
                        restore_window(i);
                    resize = i;
                    resize_x = x;
                    resize_y = y;
                    resize_w = windows[i].w;
                    resize_h = windows[i].h;
                    return 1;
                }
                if (y < windows[i].y + 40) {
                    if (x >= windows[i].x + windows[i].w - 40) {
                        window_close();
                    } else if (x >= windows[i].x + windows[i].w - 78) {
                        window_maximize(i);
                    } else if (x >= windows[i].x + windows[i].w - 114) {
                        windows[i].minimized = 1;
                        window_next();
                    } else {
                        uint32_t now = timer_get_ticks();
                        if (title_click_app == i && now - title_click_tick < 400) {
                            title_click_app = -1;
                            drag = -1;
                            window_maximize(i);
                        } else {
                            title_click_app = i;
                            title_click_tick = now;
                            windows[i].snapped = 0;
                            drag = i;
                            drag_x = x - windows[i].x;
                            drag_y = y - windows[i].y;
                        }
                    }
                    return 1;
                }
                window_focus_at(x, y);
                return 1;
            }
        }
        return menu_closed;
    }
    if (resize >= 0) {
        if (!windows[resize].open) {
            resize = -1;
            return 0;
        }
        int width = resize_w + (x - resize_x);
        int height = resize_h + (y - resize_y);
        if (width < 320)
            width = 320;
        if (height < 200)
            height = 200;
        if (width > SCREEN_WIDTH - windows[resize].x)
            width = SCREEN_WIDTH - windows[resize].x;
        if (height > SCREEN_HEIGHT - TASKBAR_HEIGHT - windows[resize].y)
            height = SCREEN_HEIGHT - TASKBAR_HEIGHT - windows[resize].y;
        if (width == windows[resize].w && height == windows[resize].h)
            return 0;
        windows[resize].w = width;
        windows[resize].h = height;
        return 1;
    }
    if (drag < 0)
        return 0;
    if (!windows[drag].open)
        return 0;
    int next_x = x - drag_x;
    int next_y = y - drag_y;
    if (next_x < 0)
        next_x = 0;
    if (next_x > SCREEN_WIDTH - windows[drag].w)
        next_x = SCREEN_WIDTH - windows[drag].w;
    if (next_y < 0)
        next_y = 0;
    if (next_y > SCREEN_HEIGHT - TASKBAR_HEIGHT - 40)
        next_y = SCREEN_HEIGHT - TASKBAR_HEIGHT - 40;
    if (next_x == windows[drag].x && next_y == windows[drag].y)
        return 0;
    windows[drag].x = next_x;
    windows[drag].y = next_y;
    return 1;
}
int window_scroll(int delta) {
    if (focus < 0)
        return 0;
    int n = windows[focus].scroll + delta;
    int visible = (windows[focus].h - (focus == 0 ? 108 : focus == 4 ? 98 : 74)) / 24 + 1;
    if (focus == 1) visible = (windows[focus].h - 110) / 24;
    if (visible < 1) visible = 1;
    int count = (int)windows[focus].content.count;
    int max = count - visible;
    if (focus == 4) {
        browser_layout(windows[4].w - 36);
        max = browser_max_scroll(windows[4].h - 106);
    }
    if (max < 0)
        max = 0;
    if (n < 0)
        n = 0;
    if (n > max)
        n = max;
    if (n == windows[focus].scroll)
        return 0;
    windows[focus].scroll = n;
    return 1;
}
int window_wheel(int x, int y, int delta) {
    if (menu || !delta) return 0;
    if (delta > 32) delta = 32;
    if (delta < -32) delta = -32;
    for (int order = DESKTOP_APP_COUNT - 1; order >= 0; order--) {
        int i = z_order[order];
        if (!windows[i].open || windows[i].minimized || x < windows[i].x ||
            x >= windows[i].x + windows[i].w || y < windows[i].y ||
            y >= windows[i].y + windows[i].h)
            continue;
        if (y < windows[i].y + 40 || i == APP_CALCULATOR - 1 || i == APP_SETTINGS - 1) return 0;
        if (i == APP_EXPLORER - 1 && explorer_scroll_preview(delta * 3)) {
            windows[i].scroll = 0;
            explorer_update(0);
            return 1;
        }
        int previous = focus;
        focus = i;
        int changed = window_scroll(delta * 3);
        focus = previous;
        return changed;
    }
    return 0;
}
static int l, t, r, b;
static void rect(int x, int y, int w, int h, uint32_t c) {
    int x2 = x + w, y2 = y + h;
    if (x < l)
        x = l;
    if (y < t)
        y = t;
    if (x2 > r)
        x2 = r;
    if (y2 > b)
        y2 = b;
    if (x2 > x && y2 > y)
        fill_rect(x, y, x2 - x, y2 - y, c);
}
static void rounded_rect(int x, int y, int w, int h, int radius, uint32_t color) {
    if (w <= 0 || h <= 0)
        return;
    if (radius * 2 > w)
        radius = w / 2;
    if (radius * 2 > h)
        radius = h / 2;
    rect(x + radius, y, w - radius * 2, h, color);
    rect(x, y + radius, w, h - radius * 2, color);
    for (int dy = 0; dy < radius; dy++)
        for (int dx = 0; dx < radius; dx++)
            if ((radius - dx) * (radius - dx) + (radius - dy) * (radius - dy) <=
                radius * radius) {
                int px[4] = {x + dx, x + w - 1 - dx, x + dx, x + w - 1 - dx};
                int py[4] = {y + dy, y + dy, y + h - 1 - dy, y + h - 1 - dy};
                for (int corner = 0; corner < 4; corner++)
                    if (px[corner] >= l && px[corner] < r && py[corner] >= t && py[corner] < b)
                        put_pixel_rgb(px[corner], py[corner], color);
            }
}
static void draw_line(int x0, int y0, int x1, int y1, uint32_t color) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        if (x0 >= l && x0 < r && y0 >= t && y0 < b)
            put_pixel_rgb(x0, y0, color);
        if (x0 == x1 && y0 == y1)
            break;
        int doubled = error * 2;
        if (doubled >= dy) {
            error += dy;
            x0 += sx;
        }
        if (doubled <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}
static void label(const char *s, int x, int y, int end) {
    while (*s && x < end) {
        const CachedGlyph *g = glyph_cache_get((uint8_t)*s++);
        if (!g) {
            x += 10;
            continue;
        }
        int gx = x + g->offset_x, gy = y + g->offset_y;
        if (g->bitmap && gx < r && gy < b && gx + g->width > l && gy + g->height > t)
            for (int j = 0; j < g->height; j++)
                for (int k = 0; k < g->width; k++)
                    if (g->bitmap[j * g->width + k] && gx + k >= l && gx + k < r && gy + j >= t &&
                        gy + j < b && gx + k < end)
                        put_pixel_rgb(gx + k, gy + j, ink);
        x += g->advance ? g->advance : 10;
    }
}
static void draw_toast(void) {
    if (!toast[0] || (int32_t)(toast_until - timer_get_ticks()) <= 0)
        return;
    int width = 380;
    int limit = SCREEN_WIDTH - 40;
    if (width > limit)
        width = limit;
    if (width < 140)
        return;
    int height = 58;
    int x = SCREEN_WIDTH - width - 20;
    int y = SCREEN_HEIGHT - TASKBAR_HEIGHT - height - 18;
    rect(x + 3, y + 5, width, height, 0x080c14);
    rounded_rect(x, y, width, height, 10, gui_theme_light() ? 0xeef2f8 : 0x1e2836);
    rect(x + 1, y + 10, 4, height - 20, gui_theme_accent());
    ink = gui_theme_light() ? 0x354153 : 0xe6edf6;
    label("PhobOS", x + 18, y + 24, x + width - 12);
    ink = gui_theme_light() ? 0x5b6675 : 0xaab6c6;
    label(toast, x + 18, y + 44, x + width - 12);
}
static int settings_sidebar_width(int width) {
    return width >= 980 ? 224 : width >= 720 ? 190 : 150;
}
static int settings_content_left(int x, int width) {
    return x + settings_sidebar_width(width) + 18;
}
static uint32_t lerp_color(uint32_t from, uint32_t to, unsigned amount) {
    unsigned inverse = 255 - amount;
    unsigned r = (((from >> 16) & 255) * inverse + ((to >> 16) & 255) * amount) / 255;
    unsigned g = (((from >> 8) & 255) * inverse + ((to >> 8) & 255) * amount) / 255;
    unsigned b = ((from & 255) * inverse + (to & 255) * amount) / 255;
    return RGB(r, g, b);
}
static int settings_accent_x(int x, int width, int index) {
    int left = settings_content_left(x, width) + 18;
    int available = width - settings_sidebar_width(width) - 54;
    int step = available > 38 ? (available - 38) / 5 : 42;
    return left + index * step;
}
static void settings_button(int x, int y, int width, int height, const char *caption,
                            int selected) {
    uint32_t background = selected ? gui_theme_accent() : gui_theme_titlebar();
    rounded_rect(x, y, width, height, 9, background);
    ink = selected ? 0xffffff : gui_theme_text();
    label(caption, x + 12, y + height / 2 + 5, x + width - 8);
}
static void calculator_draw(int x, int y, int width, int height) {
    char expression[96];
    calculator_input(expression, (width - 40) / 12);
    rounded_rect(x + 14, y + 48, width - 28, 42, 8, gui_theme_surface());
    ink = gui_theme_text();
    label(expression, x + 24, y + 76, x + width - 24);
    ink = gui_theme_accent();
    label(calculator_result(), x + 24, y + 120, x + width - 24);
    int pad = calculator_pad_width(width), step = calculator_row_height(height);
    for (unsigned button = 0; button < 21; button++) {
        unsigned row = button / 4, col = button % 4;
        settings_button(x + 14 + col * (pad / 4), y + 152 + row * step,
                        button == 20 ? pad - 4 : pad / 4 - 4, step - 4,
                        calculator_button_label(button), button == 20);
    }
    ink = gui_theme_text();
    if (width >= 720) {
        int hx = x + pad + 38;
        label("History", hx, y + 168, x + width - 18);
        unsigned count = calculator_history_count();
        for (unsigned i = 0; i < count && y + 196 + (int)i * 24 < y + height - 46; i++)
            label(calculator_history(count - 1 - i), hx, y + 196 + i * 24, x + width - 18);
    }
    ink = gui_theme_muted();
    label("Enter: calculate | C: clear | ans: last result | Display: 6 decimals",
          x + 14, y + height - 16, x + width - 14);
}
static void settings_page_draw(int x, int y, int width, int height) {
    int sidebar = settings_sidebar_width(width);
    int main_x = x + sidebar + 18;
    int main_width = width - sidebar - 30;
    if (main_width < 1)
        return;
    rect(x + 10, y + 46, width - 20, height - 56, gui_theme_window());
    rounded_rect(x + 14, y + 56, sidebar - 6, height - 76, 12, gui_theme_surface());
    static const char *pages[] = {"Personalization", "Display", "System"};
    for (int page = 0; page < 3; page++)
        settings_button(x + 24, y + 72 + page * 52, sidebar - 26, 42, pages[page],
                        settings_page == page);

    ink = gui_theme_text();
    if (settings_page == 0) {
        label("Personalization", main_x + 14, y + 82, x + width - 18);
        ink = gui_theme_muted();
        label("Make the desktop feel like yours.", main_x + 14, y + 106, x + width - 18);
        rounded_rect(main_x + 8, y + 120, main_width - 16, 104, 12, gui_theme_surface());
        ink = gui_theme_text();
        label("Accent color", main_x + 22, y + 148, x + width - 22);
        for (int color = 0; color < 6; color++) {
            int sx = settings_accent_x(x, width, color);
            rounded_rect(sx, y + 163, 38, 38, 11,
                         gui_theme_accent_index() == color ? 0xffffff : gui_theme_titlebar());
            rounded_rect(sx + 4, y + 167, 30, 30, 9, gui_theme_accent_at(color));
        }

        rounded_rect(main_x + 8, y + 236, main_width - 16, 80, 12, gui_theme_surface());
        ink = gui_theme_text();
        label("Appearance", main_x + 22, y + 265, x + width - 22);
        ink = gui_theme_muted();
        label(gui_theme_light() ? "Light theme" : "Dark theme", main_x + 22, y + 290,
              x + width - 210);
        settings_button(x + width - 184, y + 251, 150, 48,
                        gui_theme_light() ? "Dark theme" : "Light theme", 0);

        rounded_rect(main_x + 8, y + 328, main_width - 16, height - 354, 12,
                    gui_theme_surface());
        ink = gui_theme_text();
        label("Desktop background", main_x + 22, y + 357, x + width - 22);
        static const char *wallpapers[] = {"Original", "Aurora", "Ocean", "Sunset"};
        static const uint32_t preview_colors[] = {0x26354d, 0x315e7c, 0x422d73, 0x9a583f};
        int card_left = main_x + 18;
        int card_gap = 10;
        int card_width = (main_width - 52) / 4;
        if (card_width > 250)
            card_width = 250;
        if (card_width < 58)
            card_width = 58;
        int card_height = height - 432;
        if (card_height < 48)
            card_height = 48;
        for (int item = 0; item < 4; item++) {
            int cx = card_left + item * (card_width + card_gap);
            int cy = y + 370;
            rounded_rect(cx, cy, card_width, card_height, 8,
                         gui_theme_wallpaper() == item ? gui_theme_accent() : gui_theme_titlebar());
            int preview_height = card_height - 32;
            if (preview_height < 12)
                preview_height = 12;
            uint32_t base = item == 0 ? 0x26354d : preview_colors[item];
            for (int band = 0; band < 5; band++)
                rect(cx + 4, cy + 4 + band * preview_height / 5, card_width - 8,
                     preview_height / 5 + 1,
                     lerp_color(base, item == 0 ? 0x111827 : gui_theme_accent(),
                                (unsigned)(band * 28 + 12)));
            rect(cx + 4, cy + 4 + preview_height * 2 / 3, card_width - 8, 3,
                 gui_theme_accent());
            ink = gui_theme_wallpaper() == item ? 0xffffff : gui_theme_text();
            label(wallpapers[item], cx + 7, cy + card_height - 8, cx + card_width - 4);
            ink = gui_theme_text();
        }
    } else if (settings_page == 1) {
        label("Display", main_x + 14, y + 82, x + width - 18);
        ink = gui_theme_muted();
        label("Resolution and graphics information.", main_x + 14, y + 106, x + width - 18);
        rounded_rect(main_x + 8, y + 124, main_width - 16, 156, 12, gui_theme_surface());
        ink = gui_theme_text();
        label("Active resolution", main_x + 24, y + 158, x + width - 24);
        char resolution[28];
        char *end = resolution;
        number(end, (uint32_t)SCREEN_WIDTH);
        while (*end)
            end++;
        *end++ = ' ';
        *end++ = 'x';
        *end++ = ' ';
        number(end, (uint32_t)SCREEN_HEIGHT);
        label(resolution, main_x + 24, y + 198, x + width - 24);
        ink = gui_theme_muted();
        label("Selected by UEFI at boot; up to Full HD when supported.",
              main_x + 24, y + 236, x + width - 24);
        rounded_rect(main_x + 8, y + 296, main_width - 16, 100, 12, gui_theme_surface());
        ink = gui_theme_text();
        label("Rendering", main_x + 24, y + 330, x + width - 24);
        ink = gui_theme_muted();
        label("Hardware framebuffer with software-composited windows.",
              main_x + 24, y + 364, x + width - 24);
    } else {
        label("System", main_x + 14, y + 82, x + width - 18);
        ink = gui_theme_muted();
        label("About this PhobOS installation.", main_x + 14, y + 106, x + width - 18);
        rounded_rect(main_x + 8, y + 124, main_width - 16, 148, 12, gui_theme_surface());
        ink = gui_theme_text();
        label("PhobOS", main_x + 24, y + 158, x + width - 24);
        ink = gui_theme_muted();
        label("64-bit UEFI desktop", main_x + 24, y + 190, x + width - 24);
        label("Native kernel, FAT32 storage and software GUI.",
              main_x + 24, y + 220, x + width - 24);
        ink = gui_theme_text();
        label("Quick actions", main_x + 18, y + 312, x + width - 18);
        settings_button(main_x + 12, y + 332, (main_width - 36) / 2, 48, "Open Terminal", 0);
        settings_button(main_x + 24 + (main_width - 36) / 2, y + 332,
                        (main_width - 36) / 2, 48, "Open Files", 0);
    }
}

static void settings_page_click(int window, int x, int y) {
    int width = windows[window].w;
    int sidebar = settings_sidebar_width(width);
    if (x >= 12 && x < 12 + sidebar && y >= 72 && y < 72 + 3 * 52) {
        settings_page = (y - 72) / 52;
        return;
    }
    int main_x = settings_content_left(windows[window].x, width);
    if (settings_page == 0) {
        for (int color = 0; color < 6; color++) {
            int sx = settings_accent_x(windows[window].x, width, color) - windows[window].x;
            if (x >= sx && x < sx + 38 && y >= 163 && y < 201) {
                gui_theme_set_accent(color);
                return;
            }
        }
        if (x >= width - 184 && x < width - 34 && y >= 251 && y < 299) {
            gui_theme_set_light(!gui_theme_light());
            return;
        }
        int card_width = (width - settings_sidebar_width(width) - 82) / 4;
        if (card_width > 250)
            card_width = 250;
        if (card_width < 58)
            card_width = 58;
        int cards_left = main_x - windows[window].x + 18;
        int card_height = windows[window].h - 432;
        if (card_height < 48)
            card_height = 48;
        if (y >= 370 && y < 370 + card_height && x >= cards_left) {
            int item = (x - cards_left) / (card_width + 10);
            int within = (x - cards_left) % (card_width + 10);
            if (item >= 0 && item < 4 && within < card_width)
                gui_theme_set_wallpaper(item);
        }
    } else if (settings_page == 2 && y >= 332 && y < 380) {
        int action_width = (width - sidebar - 66) / 2;
        if (x >= sidebar + 30 && x < sidebar + 30 + action_width)
            window_open(1);
        else if (x >= sidebar + 42 + action_width &&
                 x < sidebar + 42 + action_width * 2)
            window_open(2);
    }
}

static void draw_start_menu(void) {
    int x, y, w, h;
    menu_bounds(&x, &y, &w, &h);
    ink = gui_theme_text();
    rounded_rect(x + 4, y + 6, w, h, 18, 0x080b12);
    rounded_rect(x, y, w, h, 18, gui_theme_window());
    rounded_rect(x + 1, y + 1, w - 2, h - 2, 17, gui_theme_surface());

    rounded_rect(x + 20, y + 18, w - 40, 38, 12, gui_theme_window());
    label(menu_search_len ? menu_search : "Search apps, settings, documents", x + 36, y + 43,
          x + w - 30);
    if (menu_search_active && menu_search_len < sizeof(menu_search) - 1)
        fill_rect(x + 36 + (int)menu_search_len * 9, y + 29, 1, 16, 0xdbe7f6);

    label(menu_all_apps ? "All apps" : "Pinned", x + 22, y + 83, x + w - 120);
    label(menu_all_apps ? "< Pinned" : "All apps", x + w - 112, y + 83, x + w - 16);
    int column_width = (w - 48) / 2;
    int step = menu_item_step(h);
    for (int app = 0; app < DESKTOP_APP_COUNT; app++) {
        int left, top;
        if (menu_all_apps) {
            left = x + 18;
            top = y + 108 + app * step;
            rounded_rect(left, top, w - 36, step - 4, 5, gui_theme_window());
            gui_app_icon(app + 1, left + 8, top + 2, step > 30 ? 28 : step - 6, gui_app_icon_color(app + 1));
            label(titles[app], left + 48, top + step / 2 + 5, left + w - 20);
        } else {
            int column = app % 2, row = app / 2;
            left = x + 18 + column * column_width;
            top = y + 108 + row * step;
            rounded_rect(left, top, column_width - 8, step - 8, 8, gui_theme_window());
            rounded_rect(left + 10, top + (step - 36) / 2, 36, 36, 9, gui_app_icon_color(app + 1));
            gui_app_icon(app + 1, left + 13, top + (step - 30) / 2, 30, 0xffffff);
            label(titles[app], left + 54, top + step / 2 + 5, left + column_width - 14);
        }
    }

    int recommended = y + 118 + ((DESKTOP_APP_COUNT + 1) / 2) * step;
    if (!menu_all_apps && recommended < y + h - 76) {
        label("Recommended", x + 22, recommended, x + w - 20);
        rect(x + 20, recommended + 12, w - 40, 1, 0x364254);
        label("Welcome to PhobOS", x + 24, recommended + 40, x + w - 24);
        label("Your desktop is ready", x + 24, recommended + 62, x + w - 24);
    }
    rect(x + 18, y + h - 54, w - 36, 1, 0x364254);
    label("PhobOS", x + 24, y + h - 22, x + 118);
    rounded_rect(x + w - 48, y + h - 42, 30, 30, 15, gui_theme_accent());
    label("P", x + w - 39, y + h - 20, x + w - 18);
}
void window_draw_region(int x, int y, int w, int h) {
    l = x;
    t = y;
    r = x + w;
    b = y + h;
    for (int order = 0; order < DESKTOP_APP_COUNT; order++) {
        int i = z_order[order];
        if (windows[i].open && !windows[i].minimized) {
            int a = windows[i].x, c = windows[i].y, d = windows[i].w, e = windows[i].h;
            if (a >= r || c >= b || a + d <= l || c + e <= t)
                continue;
            rounded_rect(a + 3, c + 6, d, e, 12, 0x080c14);
            rounded_rect(a, c, d, e, 12, i == focus ? gui_theme_accent() : 0x354153);
            ink = gui_theme_text();
            rounded_rect(a + 2, c + 2, d - 4, e - 4, 10, gui_theme_window());
            rect(a + 3, c + 3, d - 6, 39, i == focus ? gui_theme_titlebar()
                                                      : gui_theme_surface());
            rounded_rect(a + 12, c + 11, 20, 20, 6, gui_app_icon_color(i + 1));
            gui_app_icon(i + 1, a + 13, c + 12, 18, 0xffffff);
            label(titles[i], a + 42, c + 26, a + d - 126);
            uint32_t controls = i == focus ? gui_theme_titlebar() : gui_theme_surface();
            rect(a + d - 116, c + 4, 36, 36, controls);
            rect(a + d - 80, c + 4, 36, 36, controls);
            rect(a + d - 44, c + 4, 41, 36,
                 gui_theme_light() ? 0xf3d7da : 0x303b4b);
            uint32_t glyph = gui_theme_light() ? 0x354153 : 0xd5deea;
            rect(a + d - 105, c + 22, 13, 1, glyph);
            rect(a + d - 70, c + 14, 12, 12, glyph);
            rect(a + d - 68, c + 16, 8, 8, controls);
            uint32_t close_ink = gui_theme_light() ? 0x8e3542 : 0xffc2cb;
            draw_line(a + d - 31, c + 15, a + d - 21, c + 25, close_ink);
            draw_line(a + d - 21, c + 15, a + d - 31, c + 25, close_ink);
            if (i == 4) {
                rect(a + 6, c + 40, d - 12, 32, gui_theme_surface());
                rect(a + 8, c + 43, 28, 26, gui_theme_titlebar());
                rect(a + 42, c + 43, 28, 26, gui_theme_titlebar());
                rect(a + 76, c + 43, 48, 26, gui_theme_titlebar());
                label("<", a + 17, c + 61, a + 36);
                label(">", a + 51, c + 61, a + 70);
                label("R", a + 94, c + 61, a + 122);
                int address_left = a + 130;
                int address_right = a + d - 10;
                rect(address_left, c + 43, address_right - address_left, 26, gui_theme_window());
                int address_capacity = (address_right - address_left - 12) / 11;
                if (address_capacity < 1)
                    address_capacity = 1;
                unsigned visible_chars = (unsigned)address_capacity;
                unsigned start = browser_address_cursor >= visible_chars
                                     ? browser_address_cursor - visible_chars + 1
                                     : 0;
                int px = address_left + 6;
                for (unsigned k = start; k < browser_address_len &&
                                         px + 10 < address_right - 4; k++) {
                    char ch[2] = {browser_address[k], 0};
                    label(ch, px, c + 61, address_right - 3);
                    const CachedGlyph *g = glyph_cache_get((uint8_t)browser_address[k]);
                    px += g && g->advance ? g->advance : 10;
                }
                if (browser_address_active) {
                    int caret = address_left + 6;
                    for (unsigned k = start; k < browser_address_cursor &&
                                             px < address_right; k++) {
                        const CachedGlyph *g = glyph_cache_get((uint8_t)browser_address[k]);
                        caret += g && g->advance ? g->advance : 10;
                    }
                    if (caret >= address_right)
                        caret = address_right - 2;
                    rect(caret, c + 48, 1, 16, 0xcccccc);
                }
            }
            if (i == 4) {
                browser_layout(d - 36);
                int max_scroll = browser_max_scroll(e - 106);
                if (windows[i].scroll > max_scroll) windows[i].scroll = max_scroll;
                browser_draw_content(a + 6, c + 76, d - 12, e - 82, windows[i].scroll,
                                     l, t, r - l, b - t);
            }
            if (i == 2)
                settings_page_draw(a, c, d, e);
            if (i == APP_CALCULATOR - 1)
                calculator_draw(a, c, d, e);
            if (i == 1) {
                explorer_update(0);
                rect(a + 6, c + 40, d - 12, 32, gui_theme_surface());
                const char *normal[] = {"Up", "Folder +", "Text +", "Refresh"};
                const char *editing[] = {explorer_primary_label(), "Cancel"};
                for (int button = 0; button < (explorer_modal() ? 2 : 4); button++) {
                    rect(a + 8 + button * 88, c + 43, 84, 26, gui_theme_titlebar());
                    label(explorer_modal() ? editing[button] : normal[button],
                          a + 12 + button * 88, c + 61, a + 90 + button * 88);
                }
                rect(a + 6, c + e - 30, d - 12, 24, gui_theme_surface());
                label(explorer_status(), a + 14, c + e - 12, a + d - 10);
            }
            unsigned content_count = windows[i].content.count;
            int content_top = i == 1 ? 94 : i == 4 ? 88 : 64;
            for (unsigned j = 0;
                 i != 2 && i != 4 && i != APP_CALCULATOR - 1 && j + (unsigned)windows[i].scroll < content_count &&
                 c + content_top + (int)j * 24 < c + e - (i == 0 ? 44 : i == 1 ? 32 : 10);
                 j++)
                if (c + content_top + (int)j * 24 >= t - 20 &&
                    c + content_top + (int)j * 24 <= b + 20) {
                    if ((i == 1 && (int)(j + windows[i].scroll) == explorer_selected_row()) ||
                        (i == 3 && (int)(j + windows[i].scroll) == media_selected + 3 &&
                         media_selected >= 0))
                        rect(a + 6, c + content_top - 18 + j * 24, d - 12, 24,
                             gui_theme_accent());
                    if (i == 0) {
                        unsigned row = j + windows[i].scroll;
                        const char *s = windows[i].content.lines[row];
                        int px = a + 14;
                        for (unsigned k = 0; s[k] && px + 12 < a + d - 10; k++) {
                            char ch[2] = {s[k], 0};
                            ink = terminal_palette[terminal_colors[row][k] & 15];
                            label(ch, px, c + 64 + j * 24, a + d - 10);
                            const CachedGlyph *g = glyph_cache_get((uint8_t)s[k]);
                            px += g && g->advance ? g->advance : 10;
                        }
                        ink = 0xcccccc;
                    } else
                        label(windows[i].content.lines[j + windows[i].scroll], a + 14,
                              c + content_top + j * 24, a + d - 10);
                }
            if (i == 0) {
                int row = (int)windows[i].content.count - windows[i].scroll;
                int base = c + 64 + row * 24;
                if (base > c + e - 16)
                    base = c + e - 16;
                int px = a + 14;
                ink = 0x16c60c;
                label("PhobOS> ", px, base, a + d - 10);
                px += 88;
                ink = 0xcccccc;
                unsigned start = 0;
                int capacity = (a + d - 16 - px) / 12;
                if (capacity < 1)
                    capacity = 1;
                if (input_cursor >= (unsigned)capacity)
                    start = input_cursor - capacity + 1;
                int caret = px;
                for (unsigned k = start; k < input_len && px + 12 < a + d - 10; k++) {
                    if (k == input_cursor)
                        caret = px;
                    char ch[2] = {input[k], 0};
                    label(ch, px, base, a + d - 10);
                    const CachedGlyph *g = glyph_cache_get((uint8_t)input[k]);
                    px += g && g->advance ? g->advance : 10;
                }
                if (input_cursor == input_len)
                    caret = px;
                if (i == focus)
                    rect(caret, base - 17, 2, 20, 0xcccccc);
            }
            if (!windows[i].maximized) {
                uint32_t grip_ink = gui_theme_light() ? 0x9aa3b2 : 0x59657a;
                draw_line(a + d - 15, c + e - 5, a + d - 5, c + e - 15, grip_ink);
                draw_line(a + d - 10, c + e - 5, a + d - 5, c + e - 10, grip_ink);
            }
        }
    }
    if (menu)
        draw_start_menu();
    draw_toast();
}
void window_draw(void) { window_draw_region(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT); }

void window_menu(void) {
    menu = !menu;
    menu_all_apps = 0;
    menu_search_active = 0;
    menu_search_len = 0;
    menu_search[0] = 0;
}
int window_menu_is_open(void) { return menu; }
static int menu_find_app(void) {
    for (int app = 0; app < DESKTOP_APP_COUNT; app++)
        for (int start = 0; titles[app][start]; start++) {
            unsigned i = 0;
            while (i < menu_search_len) {
                char a = titles[app][start + (int)i];
                char b = menu_search[i];
                if (!a)
                    break;
                if (a >= 'A' && a <= 'Z')
                    a = (char)(a + 'a' - 'A');
                if (b >= 'A' && b <= 'Z')
                    b = (char)(b + 'a' - 'A');
                if (a != b)
                    break;
                i++;
            }
            if (i == menu_search_len && i)
                return app + 1;
        }
    return -1;
}
int window_key(unsigned key) {
    if (key == 27 && focus != 1) return 0;
    if (menu) {
        if (key == 13 || key == 10) {
            int app = menu_find_app();
            if (app > 0) {
                menu = 0;
                window_open(app);
            }
        } else if (key == 8 && menu_search_len) {
            menu_search[--menu_search_len] = 0;
            menu_search_active = 1;
        } else if (key >= 32 && key < 127 && menu_search_len < sizeof(menu_search) - 1) {
            menu_search[menu_search_len++] = (char)key;
            menu_search[menu_search_len] = 0;
            menu_search_active = 1;
        }
        return 1;
    }
    if (key == KEY_WINDOW_SNAP_LEFT) { window_snap(-1); return 1; }
    if (key == KEY_WINDOW_SNAP_RIGHT) { window_snap(1); return 1; }
    if (key == KEY_WINDOW_MAXIMIZE) { window_maximize_focus(); return 1; }
    if (key == KEY_WINDOW_RESTORE) { window_restore_or_minimize(); return 1; }
    if (focus == APP_CALCULATOR - 1) return calculator_key(key);
    if (focus == APP_CLOCK - 1) {
        int handled = clock_key(key);
        if (handled)
            clock_poll(&windows[focus].content, 1);
        return handled;
    }
    if (focus == APP_MONITOR - 1 && system_monitor_key(key)) {
        system_monitor_poll(&windows[focus].content, open_windows(), 1);
        return 1;
    }
    if (focus == 1) {
        int handled = explorer_key(key);
        if (handled) explorer_update(1);
        return handled;
    }
    if (focus == 3)
        return media_key(key);
    if (focus == 4) {
        if (key == KEY_BROWSER_ADDRESS) {
            browser_address_active = browser_address_selected = 1;
            browser_address_cursor = browser_address_len;
            return 1;
        }
        if (key == KEY_PAGEUP || key == KEY_PAGEDOWN) return 0;
        if (key == 9) { browser_address_active = !browser_address_active; return 1; }
        if (browser_address_active && browser_address_selected &&
            (key == 8 || key == KEY_DELETE || (key >= 32 && key < 127))) {
            browser_address_len = browser_address_cursor = 0;
            browser_address[0] = 0;
            browser_address_selected = 0;
        }
        if (key == 13 || key == 10) {
            browser_address[browser_address_len] = 0;
            char previous_url[sizeof(browser_address)];
            memcpy(previous_url, browser_url(), strlen(browser_url()) + 1);
            browser_navigate(browser_address);
            if (strcmp(previous_url, browser_url()) || !strcmp(browser_address, browser_url()))
                browser_address_sync();
            windows[4].scroll = 0;
            browser_address_active = browser_address_selected = 0;
            return 1;
        }
        if (!browser_address_active) {
            if (key == 'r' || key == 'R') {
                browser_reload();
            } else if (key == KEY_LEFT) {
                browser_back();
                browser_address_sync();
                windows[4].scroll = 0;
            } else if (key == KEY_RIGHT) {
                browser_forward();
                browser_address_sync();
                windows[4].scroll = 0;
            } else
                return 0;
            return 1;
        }
        if (key == KEY_LEFT || key == KEY_RIGHT || key == KEY_HOME || key == KEY_END)
            browser_address_selected = 0;
        if (key == KEY_LEFT && browser_address_cursor)
            browser_address_cursor--;
        else if (key == KEY_RIGHT && browser_address_cursor < browser_address_len)
            browser_address_cursor++;
        else if (key == KEY_HOME)
            browser_address_cursor = 0;
        else if (key == KEY_END)
            browser_address_cursor = browser_address_len;
        else if (key == 8 && browser_address_cursor) {
            memmove(browser_address + browser_address_cursor - 1,
                    browser_address + browser_address_cursor,
                    browser_address_len - browser_address_cursor + 1);
            browser_address_cursor--;
            browser_address_len--;
        } else if (key == KEY_DELETE && browser_address_cursor < browser_address_len) {
            memmove(browser_address + browser_address_cursor,
                    browser_address + browser_address_cursor + 1,
                    browser_address_len - browser_address_cursor);
            browser_address_len--;
        } else if (key >= 32 && key < 127 && browser_address_len < sizeof(browser_address) - 1) {
            memmove(browser_address + browser_address_cursor + 1,
                    browser_address + browser_address_cursor,
                    browser_address_len - browser_address_cursor + 1);
            browser_address[browser_address_cursor++] = (char)key;
            browser_address_len++;
        }
        return 1;
    }
    if (focus != 0)
        return 0;
    if (key == KEY_UP || key == KEY_DOWN) {
        int count = shell_history_count();
        if (history_index < 0) {
            history_index = count;
            memcpy(draft, input, input_len + 1);
        }
        if (key == KEY_UP && history_index > 0)
            history_index--;
        if (key == KEY_DOWN && history_index < count)
            history_index++;
        terminal_input(history_index == count ? draft : shell_history_get(history_index));
        return 1;
    }
    if (key == 9) {
        const char *s = shell_complete(input);
        if (s)
            terminal_input(s);
        return 1;
    }
    if (key == KEY_LEFT) {
        if (input_cursor)
            input_cursor--;
        return 1;
    }
    if (key == KEY_RIGHT) {
        if (input_cursor < input_len)
            input_cursor++;
        return 1;
    }
    if (key == 8) {
        if (input_cursor) {
            memmove(input + input_cursor - 1, input + input_cursor, input_len - input_cursor + 1);
            input_cursor--;
            input_len--;
        }
        return 1;
    }
    if (key == 13 || key == 10) {
        char command[GD_COLUMNS];
        memcpy(command, input, input_len + 1);
        console_set_color(CONSOLE_GREEN);
        const char *prompt = "PhobOS> ";
        while (*prompt)
            terminal_put(*prompt++);
        console_set_color(CONSOLE_WHITE);
        for (unsigned i = 0; i < input_len; i++)
            terminal_put(input[i]);
        terminal_put('\n');
        if (input_len) {
            shell_history_add(command);
            console_redirect(terminal_put, terminal_clear);
            shell_execute(command);
            console_redirect(0, 0);
        }
        input_len = 0;
        input_cursor = 0;
        input[0] = 0;
        history_index = -1;
        window_scroll(GD_LINES);
        return 1;
    }
    if (key >= 32 && key < 127 && input_len < GD_COLUMNS - 1) {
        memmove(input + input_cursor + 1, input + input_cursor, input_len - input_cursor + 1);
        input[input_cursor++] = key;
        input_len++;
        return 1;
    }
    return 0;
}
/* If you remove this, the next person gets to meet the hardware personally. */
