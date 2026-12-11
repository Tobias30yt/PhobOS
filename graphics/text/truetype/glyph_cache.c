#include "glyph_cache.h"
#include "framebuffer.h"
#include "glyph.h"
#include "memory.h"
#include "rasterizer.h"

static CachedGlyph cache[GLYPH_CACHE_SIZE];

static TTFFont *active_font;
static int font_size;

static uint32_t cache_hits;
static uint32_t cache_misses;
static uint32_t cache_memory;

static uint16_t get_advance(uint16_t index) {
    if (active_font->hhea.length < 36)
        return font_size / 2;

    uint16_t metrics = ttf_read16(active_font->data + active_font->hhea.offset + 34);

    if (!metrics)
        return font_size / 2;

    if (index >= metrics)
        index = metrics - 1;

    uint32_t offset = index * 4;

    if (offset + 2 > active_font->hmtx.length)
        return font_size / 2;

    uint16_t advance = ttf_read16(active_font->data + active_font->hmtx.offset + offset);

    return advance * font_size / active_font->units_per_em;
}

static void release_entry(CachedGlyph *entry) {
    if (entry->bitmap) {
        cache_memory -= (uint32_t)entry->width * entry->height;

        kfree(entry->bitmap);
    }

    entry->bitmap = 0;
    entry->valid = 0;
    entry->width = 0;
    entry->height = 0;
}

void glyph_cache_clear(void) {
    for (int i = 0; i < GLYPH_CACHE_SIZE; i++)
        release_entry(&cache[i]);

    cache_hits = 0;
    cache_misses = 0;
    cache_memory = 0;
}

void glyph_cache_init(TTFFont *font, int size) {
    glyph_cache_clear();

    active_font = font;
    font_size = size;
}

const CachedGlyph *glyph_cache_get(uint32_t unicode) {
    if (!active_font)
        return 0;

    CachedGlyph *entry = &cache[unicode % GLYPH_CACHE_SIZE];

    if (entry->valid && entry->unicode == unicode) {
        cache_hits++;
        return entry;
    }

    cache_misses++;

    release_entry(entry);

    uint16_t index = ttf_get_glyph_index(active_font, unicode);

    TTFGlyph glyph;

    if (ttf_get_glyph(active_font, index, &glyph) != 0)
        return 0;

    int result = raster_create_bitmap(active_font, &glyph, font_size, entry);

    ttf_free_glyph(&glyph);

    if (result != 0)
        return 0;

    entry->unicode = unicode;
    entry->advance = get_advance(index);
    entry->valid = 1;

    cache_memory += (uint32_t)entry->width * entry->height;

    return entry;
}

int glyph_cache_draw(uint32_t unicode, int x, int y, uint32_t color) {
    const CachedGlyph *glyph = glyph_cache_get(unicode);

    if (!glyph)
        return -1;

    for (int row = 0; row < glyph->height; row++) {
        for (int col = 0; col < glyph->width; col++) {
            if (glyph->bitmap[row * glyph->width + col]) {
                put_pixel_rgb(x + glyph->offset_x + col, y + glyph->offset_y + row, color);
            }
        }
    }

    return glyph->advance;
}

uint32_t glyph_cache_get_hits(void) { return cache_hits; }

uint32_t glyph_cache_get_misses(void) { return cache_misses; }

uint32_t glyph_cache_get_memory(void) { return cache_memory; }
/* The comment is shorter than the bug report would have been. */
