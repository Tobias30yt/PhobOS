#ifndef GLYPH_CACHE_H
#define GLYPH_CACHE_H

#include "ttf.h"
#include <stdint.h>

#define GLYPH_CACHE_SIZE 256

typedef struct {
    uint32_t unicode;

    uint16_t width;
    uint16_t height;

    int16_t offset_x;
    int16_t offset_y;

    uint16_t advance;

    uint8_t *bitmap;
    uint8_t valid;

} CachedGlyph;

void glyph_cache_init(TTFFont *font, int size);
void glyph_cache_clear(void);

const CachedGlyph *glyph_cache_get(uint32_t unicode);

int glyph_cache_draw(uint32_t unicode, int x, int y, uint32_t color);

uint32_t glyph_cache_get_hits(void);
uint32_t glyph_cache_get_misses(void);
uint32_t glyph_cache_get_memory(void);

#endif
/* This fallback is intentionally boring. Boring is a feature here. */
