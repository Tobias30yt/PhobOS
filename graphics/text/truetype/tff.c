#include "boot_trace.h"
#include "fat32.h"
#include "memory.h"
#include "ttf.h"

uint16_t ttf_read16(const uint8_t *data) { return ((uint16_t)data[0] << 8) | (uint16_t)data[1]; }

uint32_t ttf_read32(const uint8_t *data) {
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) |
           (uint32_t)data[3];
}

static int tag_equals(const uint8_t *tag, const char *name) {
    for (int i = 0; i < 4; i++) {
        if (tag[i] != (uint8_t)name[i])
            return 0;
    }

    return 1;
}

static int find_table(TTFFont *font, const char *name, TTFTable *table) {
    uint16_t count = ttf_read16(font->data + 4);

    for (uint16_t i = 0; i < count; i++) {
        uint32_t position = 12 + i * 16;

        if (position + 16 > font->size)
            return -1;

        uint8_t *entry = font->data + position;

        if (!tag_equals(entry, name))
            continue;

        uint32_t offset = ttf_read32(entry + 8);
        uint32_t length = ttf_read32(entry + 12);

        if (offset > font->size || length > font->size - offset)
            return -1;

        table->offset = offset;
        table->length = length;

        return 0;
    }

    return -1;
}

int ttf_load(const char *filename, TTFFont *font) {
    if (!font || !filename)
        return -1;

    font->data = 0;
    font->size = 0;

    FAT32File file;

    boot_trace("[TTF] opening font\r\n");
    if (fat32_open(filename, &file) != 0)
        return -1;

    boot_trace("[TTF] font opened\r\n");
    if (file.size < 12 || file.size > 8 * 1024 * 1024)
        return -1;

    boot_trace("[TTF] allocating font\r\n");
    font->data = kmalloc(file.size);

    if (!font->data)
        return -1;

    font->size = file.size;

    boot_trace("[TTF] reading font\r\n");
    int bytes = fat32_read(&file, font->data, font->size);

    boot_trace("[TTF] read returned\r\n");
    if (bytes < 0 || (uint32_t)bytes != font->size)
        goto error;

    boot_trace("[TTF] parsing tables\r\n");
    // TrueType signature
    if (ttf_read32(font->data) != 0x00010000)
        goto error;

    if (find_table(font, "head", &font->head) != 0 || find_table(font, "maxp", &font->maxp) != 0 ||
        find_table(font, "cmap", &font->cmap) != 0 || find_table(font, "loca", &font->loca) != 0 ||
        find_table(font, "glyf", &font->glyf) != 0 || find_table(font, "hhea", &font->hhea) != 0 ||
        find_table(font, "hmtx", &font->hmtx) != 0)
        goto error;

    if (font->head.length < 54 || font->maxp.length < 6)
        goto error;

    font->units_per_em = ttf_read16(font->data + font->head.offset + 18);

    font->loca_format = (int16_t)ttf_read16(font->data + font->head.offset + 50);

    font->glyph_count = ttf_read16(font->data + font->maxp.offset + 4);

    if (font->units_per_em < 16 || font->units_per_em > 16384 || font->glyph_count == 0)
        goto error;

    if (font->loca_format != 0 && font->loca_format != 1)
        goto error;

    boot_trace("[TTF] loaded\r\n");
    return 0;

error:
    ttf_unload(font);

    return -1;
}

void ttf_unload(TTFFont *font) {
    if (!font)
        return;

    if (font->data)
        kfree(font->data);

    font->data = 0;
    font->size = 0;
}