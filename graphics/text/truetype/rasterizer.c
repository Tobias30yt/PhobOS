#include "rasterizer.h"
#include "framebuffer.h"
#include "memory.h"

#define FP 256
#define CURVE_STEPS 12
#define MAX_EDGES 8192

typedef struct {
    int32_t x;
    int32_t y;
} Point;

typedef struct {
    Point a;
    Point b;
} Edge;

typedef struct {
    Edge *edges;
    uint32_t count;
    int failed;
} EdgeBuffer;

static Point midpoint(Point a, Point b) {
    Point result;

    result.x = (a.x + b.x) / 2;
    result.y = (a.y + b.y) / 2;

    return result;
}

static Point transform(const TTFFont *font, GlyphPoint point, int size) {
    Point result;

    result.x = point.x * size * FP / font->units_per_em;

    result.y = -point.y * size * FP / font->units_per_em;

    return result;
}

static void add_edge(EdgeBuffer *buffer, Point a, Point b) {
    if (a.x == b.x && a.y == b.y)
        return;

    if (buffer->count >= MAX_EDGES) {
        buffer->failed = 1;
        return;
    }

    buffer->edges[buffer->count].a = a;
    buffer->edges[buffer->count].b = b;

    buffer->count++;
}

static Point interpolate(Point a, Point b, int t) {
    Point result;

    result.x = a.x + (b.x - a.x) * t / FP;

    result.y = a.y + (b.y - a.y) * t / FP;

    return result;
}

static void add_curve(EdgeBuffer *buffer, Point start, Point control, Point end) {
    Point previous = start;

    for (int i = 1; i <= CURVE_STEPS; i++) {
        int t = i * FP / CURVE_STEPS;

        Point a = interpolate(start, control, t);
        Point b = interpolate(control, end, t);

        Point current = interpolate(a, b, t);

        add_edge(buffer, previous, current);

        previous = current;
    }
}

static void build_contour(const TTFFont *font, const TTFGlyph *glyph, EdgeBuffer *buffer,
                          uint32_t first, uint32_t last, int size) {
    uint32_t count = last - first + 1;

    if (!count)
        return;

    GlyphPoint first_point = glyph->points[first];
    GlyphPoint last_point = glyph->points[last];

    Point start;
    uint32_t index;
    uint32_t remaining;

    if (first_point.on_curve) {
        start = transform(font, first_point, size);
        index = 1;
        remaining = count - 1;
    } else if (last_point.on_curve) {
        start = transform(font, last_point, size);
        index = 0;
        remaining = count - 1;
    } else {
        start = midpoint(transform(font, first_point, size), transform(font, last_point, size));

        index = 0;
        remaining = count;
    }

    Point current = start;

    while (remaining) {
        GlyphPoint raw = glyph->points[first + index % count];

        Point point = transform(font, raw, size);

        if (raw.on_curve) {
            add_edge(buffer, current, point);

            current = point;
            index++;
            remaining--;
        } else {
            Point end;

            if (remaining == 1) {
                end = start;

                index++;
                remaining--;
            } else {
                GlyphPoint next = glyph->points[first + (index + 1) % count];

                Point next_point = transform(font, next, size);

                if (next.on_curve) {
                    end = next_point;

                    index += 2;
                    remaining -= 2;
                } else {
                    end = midpoint(point, next_point);

                    index++;
                    remaining--;
                }
            }

            add_curve(buffer, current, point, end);

            current = end;
        }
    }

    add_edge(buffer, current, start);
}

static int point_inside(const EdgeBuffer *buffer, int32_t x, int32_t y) {
    int winding = 0;

    for (uint32_t i = 0; i < buffer->count; i++) {
        Point a = buffer->edges[i].a;
        Point b = buffer->edges[i].b;

        int64_t cross = (int64_t)(b.x - a.x) * (y - a.y) - (int64_t)(x - a.x) * (b.y - a.y);

        if (a.y <= y) {
            if (b.y > y && cross > 0)
                winding++;
        } else {
            if (b.y <= y && cross < 0)
                winding--;
        }
    }

    return winding != 0;
}

static int floor_fp(int value) {
    if (value >= 0)
        return value / FP;

    return -((-value + FP - 1) / FP);
}

static int ceil_fp(int value) { return -floor_fp(-value); }

static uint16_t glyph_advance(const TTFFont *font, uint16_t glyph_index, int size) {
    if (font->hhea.length < 36)
        return size / 2;

    uint16_t metrics = ttf_read16(font->data + font->hhea.offset + 34);

    if (!metrics)
        return size / 2;

    if (glyph_index >= metrics)
        glyph_index = metrics - 1;

    uint32_t offset = glyph_index * 4;

    if (offset + 2 > font->hmtx.length)
        return size / 2;

    uint16_t advance = ttf_read16(font->data + font->hmtx.offset + offset);

    return advance * size / font->units_per_em;
}

int raster_create_bitmap(const TTFFont *font, const TTFGlyph *glyph, int size,
                         CachedGlyph *output) {
    if (!font || !glyph || !output)
        return -1;

    if (!font->units_per_em || size < 1 || size > 128)
        return -1;

    output->bitmap = 0;
    output->width = 0;
    output->height = 0;
    output->offset_x = 0;
    output->offset_y = 0;

    if (!glyph->contour_count)
        return 0;

    EdgeBuffer buffer;

    buffer.edges = kmalloc(sizeof(Edge) * MAX_EDGES);

    buffer.count = 0;
    buffer.failed = 0;

    if (!buffer.edges)
        return -1;

    uint32_t first = 0;

    for (uint32_t i = 0; i < glyph->contour_count; i++) {
        uint32_t last = glyph->contour_ends[i];

        if (last < first || last >= glyph->point_count) {
            kfree(buffer.edges);
            return -1;
        }

        build_contour(font, glyph, &buffer, first, last, size);

        first = last + 1;
    }

    if (buffer.failed) {
        kfree(buffer.edges);
        return -1;
    }

    if (!buffer.count) {
        kfree(buffer.edges);
        return 0;
    }

    int min_x = buffer.edges[0].a.x;
    int min_y = buffer.edges[0].a.y;
    int max_x = min_x;
    int max_y = min_y;

    for (uint32_t i = 0; i < buffer.count; i++) {
        Point points[2] = {buffer.edges[i].a, buffer.edges[i].b};

        for (int j = 0; j < 2; j++) {
            Point p = points[j];

            if (p.x < min_x)
                min_x = p.x;
            if (p.y < min_y)
                min_y = p.y;
            if (p.x > max_x)
                max_x = p.x;
            if (p.y > max_y)
                max_y = p.y;
        }
    }

    int left = floor_fp(min_x);
    int top = floor_fp(min_y);

    int width = ceil_fp(max_x) - left;
    int height = ceil_fp(max_y) - top;

    if (width <= 0 || height <= 0) {
        kfree(buffer.edges);
        return 0;
    }

    if (width > 1024 || height > 1024) {
        kfree(buffer.edges);
        return -1;
    }

    output->bitmap = kcalloc((uint32_t)width * height, 1);

    if (!output->bitmap) {
        kfree(buffer.edges);
        return -1;
    }

    output->width = width;
    output->height = height;
    output->offset_x = left;
    output->offset_y = top;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int px = (left + x) * FP + FP / 2;
            int py = (top + y) * FP + FP / 2;

            if (point_inside(&buffer, px, py)) {
                output->bitmap[y * width + x] = 255;
            }
        }
    }

    kfree(buffer.edges);

    return 0;
}

int raster_draw_glyph(const TTFFont *font, const TTFGlyph *glyph, int x, int y, int size,
                      uint8_t color) {
    CachedGlyph bitmap;

    if (raster_create_bitmap(font, glyph, size, &bitmap) != 0) {
        return -1;
    }

    for (int row = 0; row < bitmap.height; row++) {
        for (int col = 0; col < bitmap.width; col++) {
            if (bitmap.bitmap[row * bitmap.width + col]) {
                put_pixel(x + bitmap.offset_x + col, y + bitmap.offset_y + row, color);
            }
        }
    }

    if (bitmap.bitmap)
        kfree(bitmap.bitmap);

    return 0;
}

void raster_draw_points(const TTFFont *font, const TTFGlyph *glyph, int x, int y, int size) {
    for (uint32_t i = 0; i < glyph->point_count; i++) {
        Point p = transform(font, glyph->points[i], size);

        put_pixel(x + p.x / FP, y + p.y / FP, glyph->points[i].on_curve ? 10 : 12);
    }
}

void ttf_draw_text(const TTFFont *font, const char *text, int x, int y, int size, uint8_t color) {
    int start_x = x;

    while (*text) {
        uint8_t character = (uint8_t)*text++;

        if (character == '\n') {
            x = start_x;
            y += size + 4;
            continue;
        }

        uint16_t index = ttf_get_glyph_index(font, character);

        TTFGlyph glyph;

        if (ttf_get_glyph(font, index, &glyph) == 0) {
            raster_draw_glyph(font, &glyph, x, y, size, color);

            ttf_free_glyph(&glyph);
        }

        x += glyph_advance(font, index, size);
    }
}
/* That extra check is cheaper than explaining the crash. */
