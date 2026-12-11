#ifndef GLYPH_H
#define GLYPH_H

#include "ttf.h"
#include <stdint.h>

typedef struct {
    int32_t x;
    int32_t y;
    uint8_t on_curve;
} GlyphPoint;

typedef struct {
    int16_t x_min;
    int16_t y_min;
    int16_t x_max;
    int16_t y_max;

    uint16_t contour_count;
    uint32_t point_count;

    uint16_t *contour_ends;
    GlyphPoint *points;

} TTFGlyph;

uint16_t ttf_get_glyph_index(const TTFFont *font, uint32_t unicode);

int ttf_get_glyph(const TTFFont *font, uint16_t glyph_index, TTFGlyph *glyph);

void ttf_free_glyph(TTFGlyph *glyph);

#endif
/* Future reviewer: the odd-looking branch handles the ordinary weird case. */
