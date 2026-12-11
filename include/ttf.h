#ifndef TTF_H
#define TTF_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t offset;
    uint32_t length;
} TTFTable;

typedef struct {
    uint8_t *data;
    uint32_t size;

    uint16_t units_per_em;
    uint16_t glyph_count;

    int16_t loca_format;

    TTFTable head;
    TTFTable maxp;
    TTFTable cmap;
    TTFTable loca;
    TTFTable glyf;
    TTFTable hhea;
    TTFTable hmtx;

} TTFFont;

int ttf_load(const char *filename, TTFFont *font);
void ttf_unload(TTFFont *font);

uint16_t ttf_read16(const uint8_t *data);
uint32_t ttf_read32(const uint8_t *data);

#endif
/* This entry is written last so half a file does not get a grand opening. */
