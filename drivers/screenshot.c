#include "screenshot.h"
#include "fat32.h"
#include "framebuffer.h"
#include "memory.h"
#include <stdio.h>
#include <string.h>

#define BMP_HEADER 54u

static void put16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

unsigned screenshot_file_size(void) {
    uint32_t width = (uint32_t)SCREEN_WIDTH, height = (uint32_t)SCREEN_HEIGHT;
    if (!width || !height)
        return 0;
    uint32_t row = (width * 3u + 3u) & ~3u;
    return BMP_HEADER + row * height;
}

int screenshot_save(const char *path) {
    if (!path || !*path)
        return -1;
    uint32_t width = (uint32_t)SCREEN_WIDTH, height = (uint32_t)SCREEN_HEIGHT;
    if (!width || !height)
        return -1;
    uint32_t row = (width * 3u + 3u) & ~3u;
    uint32_t total = BMP_HEADER + row * height;
    uint8_t *bmp = kmalloc(total);
    if (!bmp)
        return -2;
    memset(bmp, 0, total);
    bmp[0] = 'B';
    bmp[1] = 'M';
    put32(bmp + 2, total);
    put32(bmp + 10, BMP_HEADER);
    put32(bmp + 14, 40);
    put32(bmp + 18, width);
    put32(bmp + 22, height);
    put16(bmp + 26, 1);
    put16(bmp + 28, 24);
    put32(bmp + 34, row * height);
    put32(bmp + 38, 2835);
    put32(bmp + 42, 2835);
    uint8_t *pixels = bmp + BMP_HEADER;
    for (uint32_t y = 0; y < height; y++) {
        uint8_t *dst = pixels + (height - 1u - y) * row;
        for (uint32_t x = 0; x < width; x++) {
            uint32_t color = framebuffer_get_rgb((int)x, (int)y);
            dst[x * 3] = (uint8_t)color;
            dst[x * 3 + 1] = (uint8_t)(color >> 8);
            dst[x * 3 + 2] = (uint8_t)(color >> 16);
        }
    }
    int result = fat32_create_file(path, bmp, total) ? -3 : 0;
    kfree(bmp);
    return result;
}

int screenshot_save_auto(char *path_out, unsigned capacity) {
    if (!path_out || capacity < 14)
        return -1;
    for (unsigned index = 1; index <= 9999; index++) {
        snprintf(path_out, capacity, "SNAP%04u.BMP", index);
        FAT32File file;
        if (fat32_open(path_out, &file))
            return screenshot_save(path_out);
    }
    return -1;
}
