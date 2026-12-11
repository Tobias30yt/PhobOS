#include "framebuffer.h"
#include "bootinfo.h"
#include "memory.h"
#include "timer.h"
#include <stddef.h>
#define T 32
#define MAX 16384
uint32_t framebuffer_width, framebuffer_height;
static volatile uint8_t *video;
static uint8_t *back;
static uint32_t pitch, bpp, rp, gp, bp, txs, tys, dirty, depth;
static size_t size;
static uint8_t map[(MAX / T) * (MAX / T) / 8];
static FramebufferStats stats;
static const uint32_t *overlay;
static int ox, oy, ow, oh;
static const uint32_t palette[] = {0,        0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa,
                                   0xaa5500, 0xaaaaaa, 0x555555, 0x5555ff, 0x55ff55, 0x55ffff,
                                   0xff5555, 0xff55ff, 0xffff55, 0xffffff};
uint32_t framebuffer_palette(uint8_t c) { return palette[c & 15]; }
static uint32_t encode(uint32_t c) {
    return (((c >> 16) & 255) << rp) | (((c >> 8) & 255) << gp) | ((c & 255) << bp);
}
static void copy(void *d, const void *s, size_t n) {
    size_t q = n / 8;
    __asm__ volatile("cld; rep movsq" : "+D"(d), "+S"(s), "+c"(q)::"memory", "cc");
    q = n % 8;
    __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(q)::"memory");
}
static void zero(void *d, size_t n) {
    __asm__ volatile("cld; rep stosb" : "+D"(d), "+c"(n) : "a"(0) : "memory", "cc");
}
static void fill32(void *d, uint32_t c, size_t n) {
    __asm__ volatile("cld; rep stosl" : "+D"(d), "+c"(n) : "a"(c) : "memory", "cc");
}
static void pixel(volatile uint8_t *d, uint32_t c) {
    if (bpp == 4 && !((uintptr_t)d & 3))
        *(volatile uint32_t *)d = c;
    else {
        d[0] = c;
        d[1] = c >> 8;
        d[2] = c >> 16;
        if (bpp == 4)
            d[3] = c >> 24;
    }
}
static int clip(int *x, int *y, int *w, int *h) {
    if (*w <= 0 || *h <= 0)
        return 0;
    int64_t r = (int64_t)*x + *w, b = (int64_t)*y + *h;
    if (*x < 0)
        *x = 0;
    if (*y < 0)
        *y = 0;
    if (r > SCREEN_WIDTH)
        r = SCREEN_WIDTH;
    if (b > SCREEN_HEIGHT)
        b = SCREEN_HEIGHT;
    if (r <= *x || b <= *y)
        return 0;
    *w = (int)r - *x;
    *h = (int)b - *y;
    return 1;
}
static void mark(uint32_t x, uint32_t y) {
    uint32_t i = y * txs + x;
    uint8_t m = 1u << (i & 7);
    if (!(map[i / 8] & m)) {
        map[i / 8] |= m;
        dirty++;
    }
}
static int marked(uint32_t x, uint32_t y) {
    uint32_t i = y * txs + x;
    return map[i / 8] & (1u << (i & 7));
}
static void unmark(uint32_t x, uint32_t y) {
    uint32_t i = y * txs + x;
    map[i / 8] &= (uint8_t)~(1u << (i & 7));
    dirty--;
}
int framebuffer_init(void) {
    const BootInfo *i = boot_info;
    if (i->magic != BOOTINFO_MAGIC || (i->bpp != 24 && i->bpp != 32) || !i->framebuffer ||
        !i->width || !i->height || i->width > MAX || i->height > MAX)
        return -1;
    if (i->red_size != 8 || i->green_size != 8 || i->blue_size != 8 ||
        i->red_position + 8 > i->bpp || i->green_position + 8 > i->bpp ||
        i->blue_position + 8 > i->bpp)
        return -1;
    framebuffer_width = i->width;
    framebuffer_height = i->height;
    pitch = i->pitch;
    bpp = i->bpp / 8;
    if (pitch < framebuffer_width * bpp)
        return -1;
    size = (size_t)pitch * framebuffer_height;
    if (i->framebuffer >= 0x100000000ULL || size > 0x100000000ULL - i->framebuffer)
        return -1;
    video = (volatile uint8_t *)(uintptr_t)i->framebuffer;
    rp = i->red_position;
    gp = i->green_position;
    bp = i->blue_position;
    txs = (framebuffer_width + 31) / 32;
    tys = (framebuffer_height + 31) / 32;
    back = 0;
    overlay = 0;
    depth = dirty = 0;
    zero(map, sizeof map);
    zero(&stats, sizeof stats);
    stats.bpp = i->bpp;
    return 0;
}
int framebuffer_enable_buffering(void) {
    if (back)
        return 0;
    if (!video || !size)
        return -1;
    back = kmalloc(size);
    if (!back)
        return -1;
    copy(back, (const void *)video, size);
    return 0;
}
void framebuffer_mark_dirty(int x, int y, int w, int h) {
    if (!back || !clip(&x, &y, &w, &h))
        return;
    for (uint32_t j = y / T; j <= (uint32_t)(y + h - 1) / T; j++)
        for (uint32_t i = x / T; i <= (uint32_t)(x + w - 1) / T; i++)
            mark(i, j);
}
void framebuffer_begin(void) { depth++; }
FramebufferStats framebuffer_stats(void) { return stats; }
void framebuffer_overlay_set(const uint32_t *p, int x, int y, int w, int h) {
    if (overlay)
        framebuffer_mark_dirty(ox, oy, ow, oh);
    overlay = p;
    ox = x;
    oy = y;
    ow = w;
    oh = h;
    if (p)
        framebuffer_mark_dirty(x, y, w, h);
}
/* Compose only the intersection of the dirty region and the overlay. */
static void composite(int x, int y, int w, int h) {
    if (!overlay)
        return;
    int l = x > ox ? x : ox, t = y > oy ? y : oy, r = x + w < ox + ow ? x + w : ox + ow,
        b = y + h < oy + oh ? y + h : oy + oh;
    if (l >= r || t >= b)
        return;
    for (int j = t; j < b; j++) {
        volatile uint8_t *d = video + (size_t)j * pitch + (size_t)l * bpp;
        const uint32_t *s = overlay + (size_t)(j - oy) * ow + (l - ox);
        for (int k = l; k < r; k++, d += bpp, s++)
            pixel(d, encode(*s));
    }
    stats.bytes += (uint64_t)(r - l) * (b - t) * bpp;
}
void framebuffer_present(void) {
    if (depth)
        depth--;
    if (depth || !back || !dirty)
        return;
    uint32_t start = timer_get_ticks();
    stats.presents++;
    stats.last_tiles = dirty;
    stats.tiles += dirty;
    if (dirty == txs * tys) {
        copy((void *)video, back, size);
        stats.bytes += size;
        zero(map, sizeof map);
        dirty = 0;
        composite(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    } else
        for (uint32_t j = 0; j < tys && dirty; j++) {
            for (uint32_t i = 0; i < txs && dirty;) {
                if (!marked(i, j)) {
                    i++;
                    continue;
                }
                uint32_t a = i;
                while (i < txs && marked(i, j)) {
                    unmark(i, j);
                    i++;
                }
                int x = a * T, y = j * T, w = i * T - x, h = T;
                if (x + w > SCREEN_WIDTH)
                    w = SCREEN_WIDTH - x;
                if (y + h > SCREEN_HEIGHT)
                    h = SCREEN_HEIGHT - y;
                size_t off = (size_t)y * pitch + (size_t)x * bpp, n = (size_t)w * bpp;
                if (x == 0 && w == SCREEN_WIDTH) {
                    copy((void *)(video + off), back + off, (size_t)h * pitch);
                    stats.bytes += (size_t)h * pitch;
                } else {
                    for (int row = 0; row < h; row++, off += pitch)
                        copy((void *)(video + off), back + off, n);
                    stats.bytes += (uint64_t)n * h;
                }
                composite(x, y, w, h);
            }
        }
    stats.present_ticks += (uint32_t)(timer_get_ticks() - start);
}
void put_pixel_rgb(int x, int y, uint32_t c) {
    if (x < 0 || y < 0 || x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT)
        return;
    pixel((back ? back : video) + (size_t)y * pitch + (size_t)x * bpp, encode(c));
    if (back)
        mark(x / T, y / T);
}
void put_pixel(int x, int y, uint8_t c) { put_pixel_rgb(x, y, framebuffer_palette(c)); }
void fill_rect(int x, int y, int w, int h, uint32_t c) {
    if (!clip(&x, &y, &w, &h))
        return;
    c = encode(c);
    volatile uint8_t *d = (back ? back : video) + (size_t)y * pitch + (size_t)x * bpp;
    if (bpp == 4 && x == 0 && w == SCREEN_WIDTH && pitch == framebuffer_width * 4)
        fill32((void *)d, c, (size_t)w * h);
    else
        for (int j = 0; j < h; j++, d += pitch) {
            if (bpp == 4)
                fill32((void *)d, c, w);
            else
                for (int i = 0; i < w; i++)
                    pixel(d + (size_t)i * bpp, c);
        }
    framebuffer_mark_dirty(x, y, w, h);
}
void clear_screen_rgb(uint32_t c) { fill_rect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, c); }
void clear_screen(uint8_t c) { clear_screen_rgb(framebuffer_palette(c)); }
void framebuffer_scroll(int p) {
    if (!back || p <= 0)
        return;
    if (p >= SCREEN_HEIGHT) {
        clear_screen_rgb(0);
        return;
    }
    size_t shift = (size_t)p * pitch;
    copy(back, back + shift, size - shift);
    zero(back + size - shift, shift);
    framebuffer_mark_dirty(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
}

/* RGB source rows, with a stride measured in pixels. */
void framebuffer_blit_rgb(const uint32_t *src, int stride, int x, int y, int w, int h) {
    if (!src || stride < w || w <= 0 || h <= 0)
        return;
    int original_x = x, original_y = y;
    if (!clip(&x, &y, &w, &h))
        return;
    src += (size_t)((int64_t)y - original_y) * stride + ((int64_t)x - original_x);
    volatile uint8_t *d = (back ? back : video) + (size_t)y * pitch + (size_t)x * bpp;
    for (int j = 0; j < h; j++, d += pitch, src += stride) {
        if (bpp == 4 && rp == 16 && gp == 8 && bp == 0)
            copy((void *)d, src, (size_t)w * 4);
        else
            for (int i = 0; i < w; i++)
                pixel(d + (size_t)i * bpp, encode(src[i]));
    }
    framebuffer_mark_dirty(x, y, w, h);
}
uint32_t framebuffer_get_rgb(int x, int y) {
    if (!video || x < 0 || y < 0 || x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT)
        return 0;
    const uint8_t *src = (back ? back : (const uint8_t *)video) +
                         (size_t)y * pitch + (size_t)x * bpp;
    uint32_t value = 0;
    for (uint32_t i = 0; i < bpp; i++)
        value |= (uint32_t)src[i] << (8u * i);
    return (((value >> rp) & 255u) << 16) | (((value >> gp) & 255u) << 8) |
           ((value >> bp) & 255u);
}
/* I checked the boundary twice. The boundary checked back. */
