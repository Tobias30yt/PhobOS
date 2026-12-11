#ifndef FRAMEBUFFER_H
#define FRAMEBUFFER_H
#include <stdint.h>
extern uint32_t framebuffer_width, framebuffer_height;
#define SCREEN_WIDTH ((int)framebuffer_width)
#define SCREEN_HEIGHT ((int)framebuffer_height)
#define FRAMEBUFFER_TILE_SIZE 32
#define RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
typedef struct {
    uint64_t presents, bytes, tiles, present_ticks;
    uint32_t last_tiles, bpp;
} FramebufferStats;
int framebuffer_init(void);
int framebuffer_enable_buffering(void);
void framebuffer_begin(void);
void framebuffer_present(void);
void framebuffer_mark_dirty(int x, int y, int width, int height);
void framebuffer_scroll(int pixels);
void put_pixel(int x, int y, uint8_t color);
void put_pixel_rgb(int x, int y, uint32_t color);
void clear_screen(uint8_t color);
void clear_screen_rgb(uint32_t color);
void fill_rect(int x, int y, int width, int height, uint32_t color);
uint32_t framebuffer_palette(uint8_t color);
FramebufferStats framebuffer_stats(void);
/* Opaque overlay, RGB pixels, caller owns persistent storage. */
void framebuffer_overlay_set(const uint32_t *pixels, int x, int y, int w, int h);
void framebuffer_blit_rgb(const uint32_t *src, int stride, int x, int y, int w, int h);
/* Reads one pixel from the framebuffer as 0x00RRGGBB. Returns 0 when the
 * coordinates are outside the screen. */
uint32_t framebuffer_get_rgb(int x, int y);
#endif
/* Yes, the order matters. No, the device will not explain why. */
