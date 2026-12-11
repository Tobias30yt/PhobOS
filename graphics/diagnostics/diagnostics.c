#include "diagnostics.h"
#include "framebuffer.h"
#include "glyph_cache.h"
#include "keyboard.h"
#include "memory.h"
#include "mouse.h"
#include "timer.h"
#define W 480
#define H 300
static uint32_t *panel;
static int visible;
static uint32_t last, mouse_last;
static FramebufferStats previous;
static void text(int x, int y, const char *s, uint32_t c) {
    while (*s && x < W) {
        const CachedGlyph *g = glyph_cache_get((uint8_t)*s++);
        if (!g) {
            x += 10;
            continue;
        }
        for (int j = 0; j < g->height; j++)
            for (int i = 0; i < g->width; i++) {
                int px = x + g->offset_x + i, py = y + g->offset_y + j;
                if (px >= 0 && px < W && py >= 0 && py < H && g->bitmap[j * g->width + i])
                    panel[py * W + px] = c;
            }
        x += g->advance ? g->advance : 10;
    }
}
static void number(int x, int y, uint64_t n) {
    char b[24];
    int i = 23;
    b[i] = 0;
    do {
        b[--i] = '0' + n % 10;
        n /= 10;
    } while (n);
    text(x, y, b + i, 0xffffff);
}
static void line(int y, const char *s, uint64_t n) {
    text(12, y, s, 0xaac7e8);
    number(300, y, n);
}
void diagnostics_update(void) {
    uint32_t now = timer_get_ticks();
    int changed = keyboard_take_diagnostics_toggle();
    if (changed) {
        visible = !visible;
        if (!visible) {
            framebuffer_overlay_set(0, 0, 0, 0, 0);
            framebuffer_present();
            return;
        }
    }
    if (!visible)
        return;
    if (!panel) {
        panel = kmalloc(W * H * sizeof(uint32_t));
        if (!panel) {
            visible = 0;
            return;
        }
    }
    uint32_t dt = now - last;
    if (!changed && dt < 1000)
        return;
    FramebufferStats s = framebuffer_stats();
    uint32_t m = mouse_get_state().sequence;
    for (int i = 0; i < W * H; i++)
        panel[i] = 0x152131;
    for (int x = 0; x < W; x++) {
        panel[x] = 0x659fe5;
        panel[(H - 1) * W + x] = 0x659fe5;
    }
    for (int y = 0; y < H; y++) {
        panel[y * W] = 0x659fe5;
        panel[y * W + W - 1] = 0x659fe5;
    }
    text(12, 24, "PHOBOS GRAPHICS DIAGNOSTICS", 0xffffff);
    uint64_t elapsed = dt ? dt : 1;
    line(48, "Present updates/s", changed ? 0 : (s.presents - previous.presents) * 1000 / elapsed);
    line(71, "Mouse packets/s",
         changed ? 0 : (uint64_t)(uint32_t)(m - mouse_last) * 1000 / elapsed);
    line(94, "Present ms/s (PIT)",
         changed ? 0 : (s.present_ticks - previous.present_ticks) * 1000 / elapsed);
    line(117, "Last dirty tiles", s.last_tiles);
    line(140, "Transfer KiB/s", changed ? 0 : (s.bytes - previous.bytes) * 1000 / elapsed / 1024);
    line(163, "Width", framebuffer_width);
    line(186, "Height", framebuffer_height);
    line(209, "Color depth", s.bpp);
    line(232, "Heap used KiB", memory_get_used() / 1024);
    line(255, "Heap total KiB", memory_get_total() / 1024);
    text(12, 284, "CTRL + SHIFT + P to close", 0x8db6de);
    previous = s;
    mouse_last = m;
    last = now;
    framebuffer_overlay_set(panel, SCREEN_WIDTH - W - 12, 12, W, H);
    framebuffer_present();
}
