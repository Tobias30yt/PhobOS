#include "glyph.h"

static uint16_t cmap_format4(const uint8_t *table, uint32_t available, uint32_t unicode) {
    if (available < 16 || unicode > 0xFFFF)
        return 0;

    uint32_t length = ttf_read16(table + 2);
    uint16_t seg_count = ttf_read16(table + 6) / 2;

    if (length > available || seg_count == 0 || length < 16u + 8u * seg_count)
        return 0;

    const uint8_t *end_codes = table + 14;
    const uint8_t *start_codes = end_codes + seg_count * 2 + 2;

    const uint8_t *deltas = start_codes + seg_count * 2;

    const uint8_t *range_offsets = deltas + seg_count * 2;

    for (uint16_t i = 0; i < seg_count; i++) {
        uint16_t end = ttf_read16(end_codes + i * 2);
        uint16_t start = ttf_read16(start_codes + i * 2);

        if (unicode < start || unicode > end)
            continue;

        int16_t delta = (int16_t)ttf_read16(deltas + i * 2);

        uint16_t range = ttf_read16(range_offsets + i * 2);

        if (range == 0)
            return (uint16_t)(unicode + delta);

        uint32_t offset = (uint32_t)(range_offsets - table) + i * 2 + range + (unicode - start) * 2;

        if (offset > length || length - offset < 2)
            return 0;

        uint16_t glyph = ttf_read16(table + offset);

        if (glyph == 0)
            return 0;

        return (uint16_t)(glyph + delta);
    }

    return 0;
}

static uint16_t cmap_format12(const uint8_t *table, uint32_t available, uint32_t unicode) {
    if (available < 16)
        return 0;

    uint32_t length = ttf_read32(table + 4);
    uint32_t groups = ttf_read32(table + 12);

    if (length < 16 || length > available || groups > (length - 16) / 12)
        return 0;

    for (uint32_t i = 0; i < groups; i++) {
        const uint8_t *group = table + 16 + i * 12;

        uint32_t start = ttf_read32(group);
        uint32_t end = ttf_read32(group + 4);
        uint32_t first = ttf_read32(group + 8);

        if (unicode >= start && unicode <= end) {
            uint32_t delta = unicode - start;

            if (first > 65535 || delta > 65535 - first)
                return 0;

            return (uint16_t)(first + delta);
        }
    }

    return 0;
}

uint16_t ttf_get_glyph_index(const TTFFont *font, uint32_t unicode) {
    if (!font || !font->data || font->cmap.length < 4)
        return 0;

    const uint8_t *cmap = font->data + font->cmap.offset;

    uint16_t count = ttf_read16(cmap + 2);

    if (count > (font->cmap.length - 4) / 8)
        return 0;

    // Prefer format 12, then format 4.
    for (int pass = 0; pass < 2; pass++) {
        uint16_t wanted = pass == 0 ? 12 : 4;

        for (uint16_t i = 0; i < count; i++) {
            const uint8_t *record = cmap + 4 + i * 8;

            uint16_t platform = ttf_read16(record);
            uint16_t encoding = ttf_read16(record + 2);

            if (platform != 0 && !(platform == 3 && (encoding == 1 || encoding == 10)))
                continue;

            uint32_t offset = ttf_read32(record + 4);

            if (offset > font->cmap.length || font->cmap.length - offset < 2)
                continue;

            const uint8_t *table = cmap + offset;
            uint32_t available = font->cmap.length - offset;

            uint16_t format = ttf_read16(table);

            if (format != wanted)
                continue;

            uint16_t glyph = 0;

            if (format == 12)
                glyph = cmap_format12(table, available, unicode);

            if (format == 4)
                glyph = cmap_format4(table, available, unicode);

            if (glyph != 0 && glyph < font->glyph_count)
                return glyph;
        }
    }

    return 0;
}
/* This loop has an exit condition. We are all very proud of it. */
