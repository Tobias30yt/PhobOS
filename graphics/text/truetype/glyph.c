#include "glyph.h"
#include "memory.h"
#include <string.h>

#define X_SHORT 0x02
#define Y_SHORT 0x04
#define ON_CURVE 0x01
#define REPEAT 0x08
#define X_SAME 0x10
#define Y_SAME 0x20
#define ARG_WORDS 0x0001
#define ARGS_XY 0x0002
#define HAVE_SCALE 0x0008
#define MORE_COMPONENTS 0x0020
#define HAVE_XY_SCALE 0x0040
#define HAVE_2X2 0x0080
#define HAVE_INSTRUCTIONS 0x0100
#define SCALED_OFFSET 0x0800
#define MAX_COMPOSITE_DEPTH 16
#define MAX_COMPOSITE_COMPONENTS 256
#define MAX_COMPOSITE_POINTS 32768

static int glyph_offset(const TTFFont *font, uint32_t index, uint32_t *result) {
    uint32_t width = font->loca_format == 0 ? 2 : 4;
    uint32_t position = index * width;

    if (position > font->loca.length || font->loca.length - position < width)
        return -1;

    const uint8_t *loca = font->data + font->loca.offset + position;

    if (width == 2)
        *result = (uint32_t)ttf_read16(loca) * 2;
    else
        *result = ttf_read32(loca);

    return 0;
}

void ttf_free_glyph(TTFGlyph *glyph) {
    if (!glyph)
        return;

    kfree(glyph->points);
    kfree(glyph->contour_ends);

    glyph->points = 0;
    glyph->contour_ends = 0;
    glyph->point_count = 0;
    glyph->contour_count = 0;
}

static int get_simple_glyph(const TTFFont *font, uint16_t glyph_index, TTFGlyph *glyph) {
    if (!glyph)
        return -1;

    glyph->points = 0;
    glyph->contour_ends = 0;
    glyph->point_count = 0;
    glyph->contour_count = 0;

    glyph->x_min = 0;
    glyph->y_min = 0;
    glyph->x_max = 0;
    glyph->y_max = 0;

    if (!font || !font->data || glyph_index >= font->glyph_count)
        return -1;

    uint32_t start;
    uint32_t end;

    if (glyph_offset(font, glyph_index, &start) != 0 ||
        glyph_offset(font, (uint32_t)glyph_index + 1, &end) != 0)
        return -1;

    if (start > end || end > font->glyf.length)
        return -1;

    // Empty glyph, e.g. a space.
    if (start == end)
        return 0;

    uint32_t length = end - start;

    if (length < 10)
        return -1;

    const uint8_t *data = font->data + font->glyf.offset + start;

    int16_t contours = (int16_t)ttf_read16(data);

    glyph->x_min = (int16_t)ttf_read16(data + 2);
    glyph->y_min = (int16_t)ttf_read16(data + 4);
    glyph->x_max = (int16_t)ttf_read16(data + 6);
    glyph->y_max = (int16_t)ttf_read16(data + 8);

    if (contours < 0)
        return 1;

    if (contours == 0)
        return 0;

    glyph->contour_count = (uint16_t)contours;

    uint32_t position = 10;
    uint8_t *flags = 0;

    if ((uint32_t)contours * 2 > length - position)
        goto error;

    glyph->contour_ends = kmalloc(contours * sizeof(uint16_t));

    if (!glyph->contour_ends)
        goto error;

    // Read contour endpoints.
    for (int i = 0; i < contours; i++) {
        uint16_t endpoint = ttf_read16(data + position);

        if (i > 0 && endpoint <= glyph->contour_ends[i - 1])
            goto error;

        glyph->contour_ends[i] = endpoint;

        position += 2;
    }

    glyph->point_count = (uint32_t)glyph->contour_ends[contours - 1] + 1;

    if (position > length || length - position < 2)
        goto error;

    // Skip TrueType hinting instructions.
    uint16_t instruction_length = ttf_read16(data + position);

    position += 2;

    if (instruction_length > length - position)
        goto error;

    position += instruction_length;

    glyph->points = kmalloc(glyph->point_count * sizeof(GlyphPoint));

    flags = kmalloc(glyph->point_count);

    if (!glyph->points || !flags)
        goto error;

    // Decode point flags.
    uint32_t index = 0;

    while (index < glyph->point_count) {
        if (position >= length)
            goto error;

        uint8_t flag = data[position++];
        flags[index++] = flag;

        if (flag & REPEAT) {
            if (position >= length)
                goto error;

            uint8_t repeat = data[position++];

            if (repeat > glyph->point_count - index)
                goto error;

            while (repeat--)
                flags[index++] = flag;
        }
    }

    // Decode X coordinates.
    int32_t x = 0;

    for (uint32_t i = 0; i < glyph->point_count; i++) {
        uint8_t flag = flags[i];

        if (flag & X_SHORT) {
            if (position >= length)
                goto error;

            int32_t delta = data[position++];

            x += (flag & X_SAME) ? delta : -delta;
        } else if (!(flag & X_SAME)) {
            if (length - position < 2)
                goto error;

            x += (int16_t)ttf_read16(data + position);

            position += 2;
        }

        if (x < -32768 || x > 32767)
            goto error;

        glyph->points[i].x = x;
        glyph->points[i].on_curve = (flag & ON_CURVE) != 0;
    }

    // Decode Y coordinates.
    int32_t y = 0;

    for (uint32_t i = 0; i < glyph->point_count; i++) {
        uint8_t flag = flags[i];

        if (flag & Y_SHORT) {
            if (position >= length)
                goto error;

            int32_t delta = data[position++];

            y += (flag & Y_SAME) ? delta : -delta;
        } else if (!(flag & Y_SAME)) {
            if (length - position < 2)
                goto error;

            y += (int16_t)ttf_read16(data + position);

            position += 2;
        }

        if (y < -32768 || y > 32767)
            goto error;

        glyph->points[i].y = y;
    }

    kfree(flags);

    return 0;

error:
    kfree(flags);
    ttf_free_glyph(glyph);

    return -1;
}

static int append_component(TTFGlyph *out, TTFGlyph *part, int32_t dx, int32_t dy,
                           int16_t xx, int16_t xy, int16_t yx, int16_t yy) {
    if (part->point_count > MAX_COMPOSITE_POINTS - out->point_count ||
        part->contour_count > MAX_COMPOSITE_POINTS - out->contour_count)
        return -1;
    uint32_t point_count = out->point_count + part->point_count;
    uint16_t contour_count = (uint16_t)(out->contour_count + part->contour_count);
    GlyphPoint *points = point_count ? kmalloc(point_count * sizeof(*points)) : 0;
    uint16_t *ends = contour_count ? kmalloc(contour_count * sizeof(*ends)) : 0;
    if ((point_count && !points) || (contour_count && !ends)) {
        kfree(points);
        kfree(ends);
        return -1;
    }
    if (out->point_count)
        memcpy(points, out->points, out->point_count * sizeof(*points));
    if (out->contour_count)
        memcpy(ends, out->contour_ends, out->contour_count * sizeof(*ends));
    for (uint32_t i = 0; i < part->point_count; i++) {
        int32_t x = ((int32_t)xx * part->points[i].x + (int32_t)xy * part->points[i].y + 8192) >> 14;
        int32_t y = ((int32_t)yx * part->points[i].x + (int32_t)yy * part->points[i].y + 8192) >> 14;
        x += dx;
        y += dy;
        if (x < -32768 || x > 32767 || y < -32768 || y > 32767) {
            kfree(points);
            kfree(ends);
            return -1;
        }
        points[out->point_count + i] = part->points[i];
        points[out->point_count + i].x = x;
        points[out->point_count + i].y = y;
    }
    for (uint16_t i = 0; i < part->contour_count; i++) {
        uint32_t end = out->point_count + part->contour_ends[i];
        if (end > 65535) {
            kfree(points);
            kfree(ends);
            return -1;
        }
        ends[out->contour_count + i] = (uint16_t)end;
    }
    kfree(out->points);
    kfree(out->contour_ends);
    out->points = points;
    out->contour_ends = ends;
    out->point_count = point_count;
    out->contour_count = contour_count;
    return 0;
}

static int get_glyph(const TTFFont *font, uint16_t glyph_index, TTFGlyph *glyph,
                     uint16_t *stack, unsigned depth) {
    if (depth >= MAX_COMPOSITE_DEPTH)
        return -1;
    for (unsigned i = 0; i < depth; i++)
        if (stack[i] == glyph_index)
            return -1;
    stack[depth] = glyph_index;
    int simple = get_simple_glyph(font, glyph_index, glyph);
    if (simple <= 0)
        return simple;

    uint32_t start, end;
    if (glyph_offset(font, glyph_index, &start) || glyph_offset(font, (uint32_t)glyph_index + 1, &end) ||
        start > end || end > font->glyf.length || end - start < 10)
        return -1;
    const uint8_t *data = font->data + font->glyf.offset + start;
    uint32_t length = end - start, pos = 10;
    unsigned components = 0;
    uint16_t flags;
    do {
        if (++components > MAX_COMPOSITE_COMPONENTS || length - pos < 4)
            goto error;
        flags = ttf_read16(data + pos);
        uint16_t component_index = ttf_read16(data + pos + 2);
        pos += 4;
        int32_t arg1, arg2;
        if (flags & ARG_WORDS) {
            if (length - pos < 4)
                goto error;
            arg1 = (int16_t)ttf_read16(data + pos);
            arg2 = (int16_t)ttf_read16(data + pos + 2);
            if (!(flags & ARGS_XY)) {
                arg1 = (uint16_t)arg1;
                arg2 = (uint16_t)arg2;
            }
            pos += 4;
        } else {
            if (length - pos < 2)
                goto error;
            arg1 = (int8_t)data[pos++];
            arg2 = (int8_t)data[pos++];
            if (!(flags & ARGS_XY)) {
                arg1 = (uint8_t)arg1;
                arg2 = (uint8_t)arg2;
            }
        }
        int16_t xx = 16384, xy = 0, yx = 0, yy = 16384;
        unsigned transform_count = !!(flags & HAVE_SCALE) + !!(flags & HAVE_XY_SCALE) + !!(flags & HAVE_2X2);
        if (transform_count > 1)
            goto error;
        if (flags & HAVE_SCALE) {
            if (length - pos < 2)
                goto error;
            xx = yy = (int16_t)ttf_read16(data + pos);
            pos += 2;
        } else if (flags & HAVE_XY_SCALE) {
            if (length - pos < 4)
                goto error;
            xx = (int16_t)ttf_read16(data + pos);
            yy = (int16_t)ttf_read16(data + pos + 2);
            pos += 4;
        } else if (flags & HAVE_2X2) {
            if (length - pos < 8)
                goto error;
            xx = (int16_t)ttf_read16(data + pos);
            xy = (int16_t)ttf_read16(data + pos + 2);
            yx = (int16_t)ttf_read16(data + pos + 4);
            yy = (int16_t)ttf_read16(data + pos + 6);
            pos += 8;
        }
        TTFGlyph part = {0};
        if (component_index >= font->glyph_count ||
            get_glyph(font, component_index, &part, stack, depth + 1) != 0) {
            ttf_free_glyph(&part);
            goto error;
        }
        int32_t dx = 0, dy = 0;
        if (flags & ARGS_XY) {
            dx = arg1;
            dy = arg2;
            if (flags & SCALED_OFFSET) {
                int32_t sx = (xx * dx + xy * dy + 8192) >> 14;
                dy = (yx * dx + yy * dy + 8192) >> 14;
                dx = sx;
            }
        } else {
            if ((uint32_t)arg1 >= glyph->point_count || (uint32_t)arg2 >= part.point_count) {
                ttf_free_glyph(&part);
                goto error;
            }
            GlyphPoint p = part.points[arg2];
            int32_t px = (xx * p.x + xy * p.y + 8192) >> 14;
            int32_t py = (yx * p.x + yy * p.y + 8192) >> 14;
            dx = glyph->points[arg1].x - px;
            dy = glyph->points[arg1].y - py;
        }
        if (append_component(glyph, &part, dx, dy, xx, xy, yx, yy) != 0) {
            ttf_free_glyph(&part);
            goto error;
        }
        ttf_free_glyph(&part);
    } while (flags & MORE_COMPONENTS);
    if (flags & HAVE_INSTRUCTIONS) {
        if (length - pos < 2)
            goto error;
        uint16_t instruction_length = ttf_read16(data + pos);
        pos += 2;
        if (instruction_length > length - pos)
            goto error;
    }
    return 0;
error:
    ttf_free_glyph(glyph);
    return -1;
}

int ttf_get_glyph(const TTFFont *font, uint16_t glyph_index, TTFGlyph *glyph) {
    if (!glyph)
        return -1;
    uint16_t stack[MAX_COMPOSITE_DEPTH];
    return get_glyph(font, glyph_index, glyph, stack, 0);
}
