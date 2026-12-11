#include "taskbar.h"
#include "desktop.h"
#include "framebuffer.h"
#include "glyph_cache.h"
#include "gui_icons.h"
#include "gui_theme.h"
#include "rtc.h"
#include "timer.h"
#include "window.h"

#define APP_STEP 56
#define APP_COUNT 5

static int top;
static int hovered = -1;
static uint32_t fallback_color = 0x10141c;
static uint32_t clock_updated;
static int clock_valid;
static char clock_text[6] = "--:--";
static char date_text[9] = "--.--.--";

static uint32_t blend(uint32_t background, uint32_t foreground, unsigned alpha) {
    unsigned inverse = 255 - alpha;
    unsigned r = (((background >> 16) & 255) * inverse + ((foreground >> 16) & 255) * alpha) / 255;
    unsigned g = (((background >> 8) & 255) * inverse + ((foreground >> 8) & 255) * alpha) / 255;
    unsigned b = ((background & 255) * inverse + (foreground & 255) * alpha) / 255;
    return RGB(r, g, b);
}

static void rounded_rect(int x, int y, int w, int h, int radius, uint32_t color) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int dx = i < radius ? radius - i - 1 : i >= w - radius ? i - (w - radius) : 0;
            int dy = j < radius ? radius - j - 1 : j >= h - radius ? j - (h - radius) : 0;
            if (dx * dx + dy * dy <= radius * radius)
                put_pixel_rgb(x + i, y + j, color);
        }
}

static void text(const char *s, int x, int baseline, int end, uint32_t color) {
    while (*s && x < end) {
        const CachedGlyph *glyph = glyph_cache_get((uint8_t)*s++);
        if (!glyph) {
            x += 8;
            continue;
        }
        int gx = x + glyph->offset_x;
        int gy = baseline + glyph->offset_y;
        for (int j = 0; glyph->bitmap && j < glyph->height; j++)
            for (int i = 0; i < glyph->width; i++)
                if (glyph->bitmap[j * glyph->width + i] && gx + i < end)
                    put_pixel_rgb(gx + i, gy + j, color);
        x += glyph->advance ? glyph->advance : 8;
    }
}

static void two_digits(char *destination, unsigned value) {
    destination[0] = (char)('0' + value / 10);
    destination[1] = (char)('0' + value % 10);
}

static void update_clock(void) {
    uint32_t ticks = timer_get_ticks();
    if (clock_valid && ticks - clock_updated < 60000)
        return;
    clock_valid = 1;
    clock_updated = ticks;

    RTC_Time now;
    if (rtc_read(&now))
        return;

    two_digits(clock_text, now.hour);
    clock_text[2] = ':';
    two_digits(clock_text + 3, now.minute);
    two_digits(date_text, now.day);
    date_text[2] = '.';
    two_digits(date_text + 3, now.month);
    date_text[5] = '.';
    two_digits(date_text + 6, now.year % 100);
}

static void draw_start(int x, int y) {
    int s = 9, gap = 3;
    uint32_t hover = gui_theme_light() ? 0xd2dbe7 : 0x303b4d;
    rounded_rect(x, y, 44, 44, 10, hovered == 0 ? hover : gui_theme_taskbar());
    uint32_t blue = gui_theme_accent();
    for (int row = 0; row < 2; row++)
        for (int col = 0; col < 2; col++)
            fill_rect(x + 12 + col * (s + gap), y + 12 + row * (s + gap), s, s, blue);
}

static void draw_search(int x, int y, int w) {
    uint32_t search_bg = gui_theme_light() ? 0xd9e1eb : 0x252d3b;
    uint32_t search_fg = gui_theme_light() ? 0x38475b : 0xb7c4d6;
    rounded_rect(x, y, w, 38, 18, hovered == 0 ? 0x344154 : search_bg);
    for (int py = -5; py <= 5; py++)
        for (int px = -5; px <= 5; px++) {
            int distance = px * px + py * py;
            if (distance >= 20 && distance <= 32)
                put_pixel_rgb(x + 18 + px, y + 17 + py, search_fg);
        }
    fill_rect(x + 24, y + 23, 6, 2, search_fg);
    text("Search", x + 36, y + 24, x + w - 8, search_fg);
}

static void draw_icon(int app, int center, int y) {
    uint32_t tile = hovered == app ? 0x303b4d : gui_theme_window();
    rounded_rect(center - 23, y, 46, 46, 11, tile);
    gui_app_icon(app, center - 17, y + 6, 34, gui_app_icon_color(app));
    if (hovered == app)
        fill_rect(center - 10, y + 48, 20, 2, gui_theme_accent());
    else if (window_is_minimized(app))
        fill_rect(center - 4, y + 50, 8, 2, gui_theme_light() ? 0x9aa3b2 : 0x5c6878);
    else if (window_is_open(app))
        fill_rect(center - 6, y + 50, 12, 2, gui_theme_accent());
}

static void draw_tray(int y) {
    int x = SCREEN_WIDTH - 184;
    uint32_t tray_ink = gui_theme_light() ? 0x39485d : 0xd8e0ec;
    text("DE", x, y + 26, x + 28, tray_ink);
    x += 34;
    for (int radius = 4; radius <= 12; radius += 4)
        for (int dx = -radius; dx <= radius; dx++) {
            int square = radius * radius - dx * dx;
            int dy = 0;
            while ((dy + 1) * (dy + 1) <= square)
                dy++;
            put_pixel_rgb(x + 8 + dx, y + 17 + radius - dy, tray_ink);
        }
    fill_rect(x + 7, y + 29, 3, 3, gui_theme_accent());
    x += 28;
    fill_rect(x, y + 18, 3, 12, tray_ink);
    fill_rect(x + 3, y + 15, 11, 18, tray_ink);
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 7; i++)
            if (i * i + j * j <= (j + 2) * (j + 2))
                put_pixel_rgb(x + 15 + i, y + 17 + j * 5, tray_ink);
    text(clock_text, SCREEN_WIDTH - 66, y + 25, SCREEN_WIDTH - 8, gui_theme_text());
    text(date_text, SCREEN_WIDTH - 90, y + 45, SCREEN_WIDTH - 8, gui_theme_muted());
}

void taskbar_init(const uint32_t *wallpaper, uint32_t fallback) {
    (void)wallpaper;
    fallback_color = fallback;
    top = SCREEN_HEIGHT - TASKBAR_HEIGHT;
    hovered = -1;
}

int taskbar_hover(int x, int y) {
    int next = -1;
    if (y >= top && y < SCREEN_HEIGHT) {
        if (x >= 12 && x < 60)
            next = 0;
        int search_width = SCREEN_WIDTH >= 950 ? 190 : (SCREEN_WIDTH - 410) / 2;
        if (search_width > 0 && x >= 68 && x < 68 + search_width)
            next = 0;
        for (int app = 1; app <= APP_COUNT; app++) {
            int center = SCREEN_WIDTH / 2 + (app - 3) * APP_STEP;
            if (x >= center - 25 && x <= center + 25)
                next = app;
        }
    }
    if (next == hovered)
        return 0;
    hovered = next;
    return 1;
}

int taskbar_clock_hit(int x, int y) {
    return y >= top && y < SCREEN_HEIGHT && x >= SCREEN_WIDTH - 96 && x < SCREEN_WIDTH - 4;
}

void taskbar_draw_region(int x, int y, int w, int h) {
    if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT || x + w <= 0 || y + h <= top)
        return;
    uint32_t background = blend(fallback_color, gui_theme_taskbar(), 238);
    fill_rect(0, top, SCREEN_WIDTH, TASKBAR_HEIGHT, background);
    fill_rect(0, top, SCREEN_WIDTH, 1, 0x3b4658);
    fill_rect(0, top + 1, SCREEN_WIDTH, 1, 0x202a39);

    int button_y = top + 8;
    draw_start(16, button_y);
    int search_width = SCREEN_WIDTH >= 950 ? 190 : (SCREEN_WIDTH - 410) / 2;
    if (search_width >= 80)
        draw_search(68, top + 13, search_width);
    for (int app = 1; app <= APP_COUNT; app++)
        draw_icon(app, SCREEN_WIDTH / 2 + (app - 3) * APP_STEP, top + 7);
    update_clock();
    draw_tray(top);
}

void taskbar_draw(void) { taskbar_draw_region(0, top, SCREEN_WIDTH, TASKBAR_HEIGHT); }

int taskbar_selected(void) { return hovered; }
