#include "browser.h"
#include "framebuffer.h"
#include "glyph_cache.h"
#include "gui_theme.h"
static int left, top, right, bottom;
/* Keep missing font coverage visible instead of silently dropping characters. */
static const CachedGlyph *display_glyph(uint32_t c) {
    const CachedGlyph *g = glyph_cache_get(c);
    return g ? g : glyph_cache_get('?');
}
static int measure(uint32_t c) {
    const CachedGlyph *g = display_glyph(c);
    return g && g->advance ? g->advance : 10;
}
void browser_layout(int width) { browser_document_layout(browser_document(), width, measure); }
int browser_max_scroll(int height) {
    int value = (browser_document_height(browser_document()) - height + 25) / 26;
    return value > 0 ? value : 0;
}
static void pixel(int x, int y, uint32_t color) {
    if (x >= left && x < right && y >= top && y < bottom)
        put_pixel_rgb(x, y, color);
}
static void rectangle(int x, int y, int w, int h, uint32_t color) {
    int x0 = x > left ? x : left, y0 = y > top ? y : top, x1 = x + w < right ? x + w : right,
        y1 = y + h < bottom ? y + h : bottom;
    if (x1 > x0 && y1 > y0)
        fill_rect(x0, y0, x1 - x0, y1 - y0, color);
}
static int rounded_inset(int radius, int offset) {
    if (offset >= radius)
        return 0;
    int dy = radius - offset - 1;
    unsigned limit = (unsigned)(radius * radius - dy * dy), low = 0, high = (unsigned)radius;
    while (low < high) {
        unsigned mid = (low + high + 1) / 2;
        if (mid * mid <= limit)
            low = mid;
        else
            high = mid - 1;
    }
    return radius - (int)low;
}
static void rounded_rectangle(int x, int y, int w, int h, int radius, uint32_t color) {
    if (radius <= 0) {
        rectangle(x, y, w, h, color);
        return;
    }
    if (radius > w / 2)
        radius = w / 2;
    if (radius > h / 2)
        radius = h / 2;
    int y0 = y > top ? y : top, y1 = y + h < bottom ? y + h : bottom;
    for (int py = y0; py < y1; py++) {
        int row = py - y, from_bottom = h - row - 1;
        int inset = row < radius ? rounded_inset(radius, row)
                                 : from_bottom < radius ? rounded_inset(radius, from_bottom) : 0;
        int x0 = x + inset > left ? x + inset : left;
        int x1 = x + w - inset < right ? x + w - inset : right;
        if (x1 > x0)
            fill_rect(x0, py, x1 - x0, 1, color);
    }
}
static void draw_glyph(uint32_t c, int x, int y, uint32_t color, int bold, int italic, int size) {
    const CachedGlyph *g = display_glyph(c);
    if (!g || !g->bitmap)
        return;
    x += g->offset_x * size / 20;
    y += g->offset_y * size / 20;
    int w = g->width * size / 20, h = g->height * size / 20;
    for (int row = 0; row < h; row++) {
        int slant = italic ? (h - row) / 4 : 0;
        for (int col = 0; col < w; col++)
            if (g->bitmap[(row * 20 / size) * g->width + col * 20 / size]) {
                pixel(x + col + slant, y + row, color);
                if (bold)
                    pixel(x + col + slant + 1, y + row, color);
            }
    }
}
void browser_draw_content(int x, int y, int w, int h, int scroll, int cx, int cy, int cw, int ch) {
    left = x > cx ? x : cx;
    top = y > cy ? y : cy;
    right = x + w < cx + cw ? x + w : cx + cw;
    bottom = y + h < cy + ch ? y + h : cy + ch;
    if (right <= left || bottom <= top)
        return;
    fill_rect(left, top, right - left, bottom - top, gui_theme_window());
    browser_layout(w - 24);
    unsigned count;
    const BrowserGlyph *glyphs = browser_document_glyphs(browser_document(), &count);
    uint32_t foreground = gui_theme_text(), link = gui_theme_light() ? 0x1558b0 : 0x83baff;
    unsigned box_count;
    const BrowserBox *boxes = browser_document_boxes(browser_document(), &box_count);
    for (unsigned i = 0; i < box_count; i++) {
        const BrowserBox *b = boxes + i;
        int bx = x + 12 + b->x, by = y + b->y - scroll * 26;
        uint32_t background =
            b->background == 0xff000000u ? foreground : b->background;
        uint32_t border = b->border_color == 0xff000000u ? foreground : b->border_color;
        if (b->border && border != 0xfe000000u) {
            rounded_rectangle(bx, by, b->width, b->height, b->radius, border);
            if (background != 0xfe000000u && b->width > b->border * 2 &&
                b->height > b->border * 2)
                rounded_rectangle(bx + b->border, by + b->border,
                                  b->width - b->border * 2, b->height - b->border * 2,
                                  b->radius > b->border ? b->radius - b->border : 0,
                                  background);
        } else if (background != 0xfe000000u) {
            rounded_rectangle(bx, by, b->width, b->height, b->radius, background);
        }
    }
    const BrowserImage *images = browser_document_images(browser_document(), &box_count);
    for (unsigned i = 0; i < box_count; i++) {
        const BrowserImage *image = images + i;
        int ix = x + 12 + image->x, iy = y + image->y - scroll * 26;
        if (iy + image->height <= top || iy >= bottom)
            continue;
        int row_start = top > iy ? top - iy : 0;
        int row_end = bottom < iy + image->height ? bottom - iy : image->height;
        int col_start = left > ix ? left - ix : 0;
        int col_end = right < ix + image->width ? right - ix : image->width;
        for (int row = row_start; row < row_end; row++) {
            uint32_t sy = (uint32_t)row * image->source_height / image->height;
            for (int col = col_start; col < col_end; col++) {
                uint32_t sx = (uint32_t)col * image->source_width / image->width;
                uint32_t rgba = image->pixels[(size_t)sy * image->source_width + sx];
                unsigned alpha = rgba >> 24;
                if (!alpha)
                    continue;
                uint32_t color = rgba & 0xffffff;
                if (alpha < 255) {
                    uint32_t background = gui_theme_window();
                    unsigned inverse = 255 - alpha;
                    unsigned red = ((color >> 16) & 255) * alpha +
                                   ((background >> 16) & 255) * inverse;
                    unsigned green = ((color >> 8) & 255) * alpha +
                                     ((background >> 8) & 255) * inverse;
                    unsigned blue = (color & 255) * alpha + (background & 255) * inverse;
                    color = ((red / 255) << 16) | ((green / 255) << 8) | (blue / 255);
                }
                pixel(ix + col, iy + row, color);
            }
        }
    }
    for (unsigned i = 0; i < count; i++) {
        const BrowserGlyph *g = glyphs + i;
        int gx = x + 12 + g->x, gy = y + g->y - scroll * 26;
        if (gy < top - 12 || gy > bottom + 80)
            continue;
        uint32_t color = g->color == 0xff000000u ? (g->link ? link : foreground) : g->color;
        if (color == 0xfe000000u)
            continue;
        draw_glyph(g->codepoint, gx, gy, color, g->bold, g->italic, g->size);
        if (g->underline)
            for (int j = 0; j < measure(g->codepoint) * g->size / 20; j++)
                pixel(gx + j, gy + 3, color);
    }
    /* A separate footer clearly indicates bounded layout instead of silent truncation. */
    const char *status = browser_document_truncated(browser_document())
                             ? "Page shortened: display limit reached."
                             : browser_status();
    if (*browser_document_warning(browser_document()))
        status = browser_document_warning(browser_document());
    top = y + h - 24;
    if (top < cy)
        top = cy;
    if (bottom > top) {
        fill_rect(left, top, right - left, bottom - top, gui_theme_surface());
        int px = x + 12;
        while (*status && px < x + w - 20) {
            unsigned c = (unsigned char)*status++;
            draw_glyph(c, px, y + h - 6, gui_theme_muted(), 0, 0, 20);
            px += measure(c);
        }
    }
}
int browser_click_content(int x, int y, int scroll) {
    BrowserDocument *d = browser_document();
    unsigned image_count;
    const BrowserImage *images = browser_document_images(d, &image_count);
    x -= 12;
    y += scroll * 26;
    for (unsigned i = image_count; i; i--) {
        const BrowserImage *image = images + i - 1;
        if (x >= image->x && x < image->x + image->width &&
            y >= image->y && y < image->y + image->height) {
            int cancelled = browser_document_click(d, image->action);
            if (image->link && !cancelled)
                browser_open_link(image->link);
            return 1;
        }
    }
    unsigned count;
    const BrowserGlyph *glyphs = browser_document_glyphs(d, &count);
    for (unsigned i = 0; i < count; i++) {
        const BrowserGlyph *g = glyphs + i;
        if (x >= g->x && x < g->x + measure(g->codepoint) * g->size / 20 && y >= g->y - g->size &&
            y < g->y + 6) {
            int cancelled = browser_document_click(d, g->action);
            if (g->link && !cancelled)
                browser_open_link(g->link);
            return 1;
        }
    }
    const BrowserBox *boxes = browser_document_boxes(d, &count);
    for (unsigned i = count; i; i--) {
        const BrowserBox *b = boxes + i - 1;
        if (x >= b->x && x < b->x + b->width && y >= b->y && y < b->y + b->height) {
            browser_document_click(d, b->action);
            return 1;
        }
    }
    return 0;
}
