#include "desktop.h"
#include "framebuffer.h"
#include "gui_theme.h"
#include "memory.h"
#include "png.h"
#include "taskbar.h"

#define DESKTOP_COLOR RGB(16, 20, 28)
#define TASKBAR_COLOR RGB(28, 33, 43)
#define BORDER_COLOR RGB(55, 62, 75)
#define START_COLOR RGB(45, 85, 155)
static uint32_t *wallpaper;
static int attempted;

static uint32_t lerp_color(uint32_t from, uint32_t to, unsigned amount) {
    unsigned inverse = 255 - amount;
    unsigned r = (((from >> 16) & 255) * inverse + ((to >> 16) & 255) * amount) / 255;
    unsigned g = (((from >> 8) & 255) * inverse + ((to >> 8) & 255) * amount) / 255;
    unsigned b = ((from & 255) * inverse + (to & 255) * amount) / 255;
    return RGB(r, g, b);
}

static void draw_wallpaper_region(int x, int y, int width, int height) {
    static const uint32_t colors[4][4] = {
        {0x111827, 0x20345a, 0x111827, 0x101a2b},
        {0x102f53, 0x234d76, 0x071a32, 0x10213e},
        {0x211948, 0x4b2d70, 0x11172f, 0x202947},
        {0x572a49, 0x9a583f, 0x1d2548, 0x4a304d},
    };
    int style = gui_theme_wallpaper();
    if (style < 1 || style > 3)
        style = 1;
    const uint32_t *palette = colors[style];
    for (int py = y; py < y + height; py++) {
        unsigned vertical = SCREEN_HEIGHT > 1 ? (unsigned)((uint64_t)py * 255 / (SCREEN_HEIGHT - 1))
                                              : 0;
        uint32_t left = lerp_color(palette[0], palette[2], vertical);
        uint32_t right = lerp_color(palette[1], palette[3], vertical);
        for (int px = x; px < x + width; px++) {
            unsigned horizontal =
                SCREEN_WIDTH > 1 ? (unsigned)((uint64_t)px * 255 / (SCREEN_WIDTH - 1)) : 0;
            uint32_t color = lerp_color(left, right, horizontal);
            int wave = py - (SCREEN_HEIGHT * 2 / 3 + (px - SCREEN_WIDTH / 2) / 5);
            if (wave > -SCREEN_HEIGHT / 18 && wave < SCREEN_HEIGHT / 18)
                color = lerp_color(color, gui_theme_accent(), 20);
            put_pixel_rgb(px, py, color);
        }
    }
}

static void load_wallpaper(void) {
    if (attempted)
        return;
    attempted = 1;
    PngImage image;
    if (png_load("WALLPAPR.PNG", &image))
        return;
    if ((uint64_t)SCREEN_WIDTH * SCREEN_HEIGHT <= 4194304)
        wallpaper = kmalloc((size_t)SCREEN_WIDTH * SCREEN_HEIGHT * 4);
    if (wallpaper) {
        /* Cover the screen, preserving aspect ratio. */
        uint32_t w = image.width, h = image.height;
        if ((uint64_t)w * SCREEN_HEIGHT > (uint64_t)h * SCREEN_WIDTH)
            w = (uint64_t)h * SCREEN_WIDTH / SCREEN_HEIGHT;
        else
            h = (uint64_t)w * SCREEN_HEIGHT / SCREEN_WIDTH;
        if (!w)
            w = 1;
        if (!h)
            h = 1;
        for (int y = 0; y < SCREEN_HEIGHT; y++) {
            uint32_t sy = (image.height - h) / 2 + (uint64_t)y * h / SCREEN_HEIGHT;
            for (int x = 0; x < SCREEN_WIDTH; x++) {
                uint32_t sx = (image.width - w) / 2 + (uint64_t)x * w / SCREEN_WIDTH;
                wallpaper[(size_t)y * SCREEN_WIDTH + x] =
                    image.pixels[(size_t)sy * image.width + sx];
            }
        }
    }
    kfree(image.pixels);
}
void desktop_draw(void) {
    load_wallpaper();
    if (gui_theme_wallpaper() != 0)
        draw_wallpaper_region(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    else if (wallpaper)
        framebuffer_blit_rgb(wallpaper, SCREEN_WIDTH, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    else
        clear_screen_rgb(DESKTOP_COLOR);
    taskbar_init(wallpaper, DESKTOP_COLOR);
    taskbar_draw();
}
void desktop_draw_region(int x, int y, int width, int height) {
    if (x < 0 || y < 0 || x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT || width <= 0 || height <= 0)
        return;
    if (width > SCREEN_WIDTH - x)
        width = SCREEN_WIDTH - x;
    if (height > SCREEN_HEIGHT - y)
        height = SCREEN_HEIGHT - y;
    if (gui_theme_wallpaper() != 0)
        draw_wallpaper_region(x, y, width, height);
    else if (wallpaper)
        framebuffer_blit_rgb(wallpaper + (size_t)y * SCREEN_WIDTH + x, SCREEN_WIDTH, x, y, width,
                             height);
    else
        fill_rect(x, y, width, height, DESKTOP_COLOR);
    taskbar_draw_region(x, y, width, height);
}
/* Past me left no note. Past me and I will be discussing this later. */
