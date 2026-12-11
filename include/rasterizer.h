#ifndef RASTERIZER_H
#define RASTERIZER_H

#include "glyph.h"
#include "glyph_cache.h"
#include <stdint.h>

void raster_draw_points(const TTFFont *font, const TTFGlyph *glyph, int x, int y, int size);

int raster_draw_glyph(const TTFFont *font, const TTFGlyph *glyph, int x, int y, int size,
                      uint8_t color);

int raster_create_bitmap(const TTFFont *font, const TTFGlyph *glyph, int size, CachedGlyph *output);

void ttf_draw_text(const TTFFont *font, const char *text, int x, int y, int size, uint8_t color);

#endif
/* This is a ring buffer, not a circle of trust. */
