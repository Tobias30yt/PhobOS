#include "internal.h"
#include "lexbor/dom/interfaces/character_data.h"
#include "lexbor/html/html.h"
#include "lexbor/url/url.h"
#include "memory.h"
#include <string.h>

static void copy(char *out, size_t cap, const char *s, size_t n) {
    if (n >= cap)
        n = cap - 1;
    memcpy(out, s, n);
    out[n] = 0;
}
typedef struct {
    char *out;
    size_t length;
} UrlOutput;
static lxb_status_t url_write(const lxb_char_t *data, size_t length, void *arg) {
    UrlOutput *out = arg;
    if (length >= BROWSER_URL - out->length)
        return LXB_STATUS_ERROR_SMALL_BUFFER;
    memcpy(out->out + out->length, data, length);
    out->length += length;
    out->out[out->length] = 0;
    return LXB_STATUS_OK;
}
int browser_url_resolve(const char *base, const char *input, char out[BROWSER_URL]) {
    if (!input || strlen(input) >= BROWSER_URL)
        return -1;
    if (!strcmp(input, "about:home") || !strcmp(input, "about:blank")) {
        strcpy(out, input);
        return 0;
    }
    /* Reject controls instead of letting a parser silently remove CR/LF. */
    for (const unsigned char *p = (const unsigned char *)input; *p; p++)
        if (*p < 32 || *p == 127)
            return -1;
    lxb_url_parser_t parser = {0};
    if (lxb_url_parser_init(&parser, NULL) != LXB_STATUS_OK)
        return -1;
    lxb_url_t *base_url = NULL, *url = NULL;
    int result = -1;
    if (base && strncmp(base, "about:", 6)) {
        base_url = lxb_url_parse(&parser, NULL, (const lxb_char_t *)base, strlen(base));
        if (!base_url)
            goto done;
        lxb_url_parser_clean(&parser);
    }
    url = lxb_url_parse(&parser, base_url, (const lxb_char_t *)input, strlen(input));
    if (!url || url->username.length || url->password.length)
        goto done;
    if (url->scheme.type != LXB_URL_SCHEMEL_TYPE_HTTP &&
        url->scheme.type != LXB_URL_SCHEMEL_TYPE_HTTPS)
        goto done;
    UrlOutput dest = {out, 0};
    if (lxb_url_serialize(url, url_write, &dest, false) == LXB_STATUS_OK)
        result = 0;
done:
    lxb_url_parser_memory_destroy(&parser);
    lxb_url_parser_destroy(&parser, false);
    return result;
}
/* UTF-8 is decoded once per layout; malformed sequences become U+FFFD. */
uint32_t browser_utf8_decode(const uint8_t **data, const uint8_t *end) {
    const uint8_t *p = *data;
    uint32_t c = *p++;
    unsigned n;
    if (c < 128) {
        *data = p;
        return c;
    }
    if (c >= 0xc2 && c <= 0xdf) {
        c &= 31;
        n = 1;
    } else if (c >= 0xe0 && c <= 0xef) {
        c &= 15;
        n = 2;
    } else if (c >= 0xf0 && c <= 0xf4) {
        c &= 7;
        n = 3;
    } else {
        *data = p;
        return 0xfffd;
    }
    uint32_t min = n == 1 ? 128 : n == 2 ? 2048 : 65536;
    if ((size_t)(end - p) < n) {
        *data = p;
        return 0xfffd;
    }
    for (unsigned i = 0; i < n; i++) {
        if ((p[i] & 0xc0) != 0x80) {
            *data = p;
            return 0xfffd;
        }
        c = (c << 6) | (p[i] & 63);
    }
    *data = p + n;
    return c < min || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff) ? 0xfffd : c;
}
const lxb_char_t *browser_attribute(lxb_dom_node_t *node, const char *name, size_t *length) {
    return lxb_dom_element_get_attribute(lxb_dom_interface_element(node), (const lxb_char_t *)name,
                                         strlen(name), length);
}
static int hidden(lxb_dom_node_t *n) {
    if (n->type != LXB_DOM_NODE_TYPE_ELEMENT)
        return 0;
    return n->local_name == LXB_TAG_SCRIPT || n->local_name == LXB_TAG_STYLE ||
           n->local_name == LXB_TAG_TEMPLATE || n->local_name == LXB_TAG_HEAD ||
           n->local_name == LXB_TAG_IFRAME || n->local_name == LXB_TAG_SVG ||
           lxb_dom_element_attr_by_name(lxb_dom_interface_element(n), (const lxb_char_t *)"hidden",
                                        6) != NULL;
}
static int block(uintptr_t tag) {
    switch (tag) {
    case LXB_TAG_BODY:
    case LXB_TAG_P:
    case LXB_TAG_DIV:
    case LXB_TAG_SECTION:
    case LXB_TAG_ARTICLE:
    case LXB_TAG_HEADER:
    case LXB_TAG_FOOTER:
    case LXB_TAG_NAV:
    case LXB_TAG_MAIN:
    case LXB_TAG_H1:
    case LXB_TAG_H2:
    case LXB_TAG_H3:
    case LXB_TAG_H4:
    case LXB_TAG_H5:
    case LXB_TAG_H6:
    case LXB_TAG_UL:
    case LXB_TAG_OL:
    case LXB_TAG_LI:
    case LXB_TAG_PRE:
    case LXB_TAG_BLOCKQUOTE:
    case LXB_TAG_TR:
    case LXB_TAG_TABLE:
    case LXB_TAG_HR:
        return 1;
    default:
        return 0;
    }
}
static void align_line(BrowserDocument *d) {
    int shift = d->paint.align ? (d->right - d->x) / (d->paint.align == 1 ? 2 : 1) : 0;
    if (shift > 0)
        for (unsigned i = (unsigned)d->line_start; i < d->count; i++)
            d->glyphs[i].x += shift;
    d->line_start = (int)d->count;
}
static void newline(BrowserDocument *d, int gap) {
    if (d->x != d->left || gap) {
        align_line(d);
        d->y += d->line_height + gap;
    }
    d->x = d->left;
    d->space = 0;
    d->line_height = d->paint.line ? d->paint.line : 26 * d->paint.size / 20;
    if (d->line_height < 8)
        d->line_height = 8;
}
static int advance(BrowserDocument *d, uint32_t c) {
    int a = d->measure(c) * d->paint.size / 20;
    return a > 0 ? a : 1;
}
static void glyph(BrowserDocument *d, uint32_t c, unsigned link, int bold) {
    if (d->count == BROWSER_GLYPHS) {
        d->truncated = 1;
        return;
    }
    int a = advance(d, c);
    if (d->x + a > d->right && d->x != d->left)
        newline(d, 0);
    d->glyphs[d->count++] = (BrowserGlyph){.codepoint = c,
                                           .x = d->x,
                                           .y = d->y,
                                           .link = (uint16_t)link,
                                           .bold = (uint8_t)bold,
                                           .underline = (uint8_t)d->paint.underline,
                                           .italic = (uint8_t)d->paint.italic,
                                           .size = (uint16_t)d->paint.size,
                                           .action = (uint16_t)d->action,
                                           .color = d->paint.color};
    d->x += a;
    int line = d->paint.line ? d->paint.line : 26 * d->paint.size / 20;
    if (line > d->line_height)
        d->line_height = line;
}
static void text(BrowserDocument *d, const uint8_t *bytes, size_t length, unsigned link, int bold,
                 int pre) {
    const uint8_t *end = bytes + length;
    while (bytes < end && !d->truncated) {
        uint32_t c = browser_utf8_decode(&bytes, end);
        if (pre && (c == '\n' || c == '\r')) {
            if (c == '\n')
                newline(d, 1);
            continue;
        }
        if (c == 9 || c == 10 || c == 13 || c == 32) {
            if (pre) {
                glyph(d, ' ', link, bold);
                if (c == 9)
                    for (int i = 0; i < 3; i++)
                        glyph(d, ' ', link, bold);
            } else
                d->space = 1;
            continue;
        }
        if (c < 32 || c == 127)
            continue;
        if (d->space) {
            /* Wrap at the next word, falling back to character wrapping for long words. */
            int width = advance(d, c);
            const uint8_t *look = bytes;
            while (look < end && width < d->width) {
                uint32_t next = browser_utf8_decode(&look, end);
                if (next <= 32)
                    break;
                width += advance(d, next);
            }
            if (d->x != d->left && d->x + advance(d, ' ') + width > d->right)
                newline(d, 0);
            else if (d->x != d->left)
                glyph(d, ' ', link, bold);
            d->space = 0;
        }
        glyph(d, c, link, bold);
    }
}
BrowserDocument *browser_document_parse(const uint8_t *html, size_t length, const char *url,
                                        int plain) {
    if (!html || length > 128 * 1024 || !url)
        return NULL;
    BrowserDocument *d = kcalloc(1, sizeof(*d));
    if (!d)
        return NULL;
    copy(d->base, sizeof(d->base), url, strlen(url));
    copy(d->origin, sizeof(d->origin), url, strlen(url));
    d->dirty = 1;
    strcpy(d->title, "Untitled page");
    if (plain) {
        d->plain = kmalloc(length + 1);
        if (!d->plain)
            goto fail;
        memcpy(d->plain, html, length);
        d->plain_length = length;
        strcpy(d->title, "Text document");
        return d;
    }
    d->dom = lxb_html_document_create();
    if (!d->dom)
        goto fail;
    lxb_html_document_scripting_set(d->dom, false);
    if (lxb_html_document_parse(d->dom, html, length) != LXB_STATUS_OK)
        goto fail;
    size_t n;
    const lxb_char_t *title = lxb_html_document_title(d->dom, &n);
    if (title && n)
        copy(d->title, sizeof(d->title), (const char *)title, n);
    /* First valid base href in the parsed head, as a navigation base only. */
    lxb_dom_node_t *head = lxb_dom_interface_node(d->dom->head);
    if (head)
        for (lxb_dom_node_t *node = head->first_child; node; node = node->next)
            if (node->local_name == LXB_TAG_BASE) {
                const lxb_char_t *href = browser_attribute(node, "href", &n);
                char ref[BROWSER_URL], resolved[BROWSER_URL];
                if (href && n < BROWSER_URL) {
                    copy(ref, sizeof(ref), (const char *)href, n);
                    if (!browser_url_resolve(url, ref, resolved)) {
                        strcpy(d->base, resolved);
                        break;
                    }
                }
            }
    return d;
fail:
    browser_document_destroy(d);
    return NULL;
}
void browser_document_destroy(BrowserDocument *d) {
    if (!d)
        return;
    browser_script_destroy(d);
    for (unsigned i = 0; i < d->resource_count; i++) {
        kfree(d->resources[i].data);
        kfree(d->resources[i].pixels);
    }
    kfree(d->styles);
    if (d->dom)
        lxb_html_document_destroy(d->dom);
    if (d->plain)
        kfree(d->plain);
    kfree(d);
}
lxb_dom_node_t *browser_next_node(lxb_dom_node_t *n, lxb_dom_node_t *root) {
    if (n->first_child)
        return n->first_child;
    while (n != root && !n->next)
        n = n->parent;
    return n == root ? NULL : n->next;
}
static int prop(BrowserStyle *s, int p, int fallback) {
    return s && (s->mask & (1ull << p)) && s->value[p] != -2 ? s->value[p] : fallback;
}
static int dimension(BrowserStyle *s, int p, int fallback, int parent, int font) {
    int v = browser_css_length(prop(s, p, fallback), parent, font);
    return v < 0 ? 0 : v > 4096 ? 4096 : v;
}
void browser_document_refresh_title(BrowserDocument *d) {
    if (!d || !d->dom)
        return;
    size_t len;
    const uint8_t *title = lxb_html_document_title(d->dom, &len);
    if (title)
        copy(d->title, sizeof(d->title), (const char *)title, len);
}
void browser_document_layout(BrowserDocument *d, int width, int (*measure)(uint32_t)) {
    if (!d || !measure)
        return;
    if (width < 16)
        width = 16;
    if (d->width == width && d->measure == measure && !d->dirty)
        return;
    if (d->dirty || d->width != width) {
        d->width = width;
        browser_css_build(d);
        d->dirty = 0;
    }
    d->width = width;
    d->measure = measure;
    d->x = d->left = 0;
    d->right = width;
    d->y = 22;
    d->space = 0;
    d->paint = (BrowserPaint){.color = CSS_THEME, .size = 20};
    d->line_height = 26;
    d->line_start = 0;
    d->action = 0;
    d->count = d->link_count = d->anchor_count = d->box_count = d->action_count = 0;
    d->image_count = 0;
    d->truncated = 0;
    if (d->plain) {
        text(d, d->plain, d->plain_length, 0, 0, 1);
        d->height = d->y + 12;
        return;
    }
    struct Frame {
        lxb_dom_node_t *node;
        unsigned link;
        BrowserPaint paint;
        int exit, display, left, right, bottom, margin, box, minheight, start;
        BrowserLayout *row, *container;
        unsigned item_index;
        uint8_t flex_item, skip_sibling;
    } *stack = kcalloc(128, sizeof(*stack));
    if (!stack) {
        d->truncated = 1;
        return;
    }
    unsigned top = 0, visited = 0;
    lxb_dom_node_t *body = lxb_dom_interface_node(d->dom->body);
    if (body)
        stack[top++] = (struct Frame){.node = body, .paint = d->paint};
    while (top && !d->truncated) {
        struct Frame f = stack[--top];
        lxb_dom_node_t *n = f.node;
        if (++visited > 65536) {
            if (f.container)
                kfree(f.container);
            d->truncated = 1;
            break;
        }
        if (f.exit) {
            if (f.container) {
                d->y = f.container->grid ? browser_grid_finish(d, f.container)
                                         : browser_flex_finish(d, f.container);
                d->left = f.container->left;
                d->right = f.container->right;
                d->x = d->left;
                d->line_start = (int)d->count;
                d->line_height = f.container->line_height;
                kfree(f.container);
            }
            if (f.display) {
                newline(d, 0);
                if (d->y < f.start + f.minheight)
                    d->y = f.start + f.minheight;
                d->y += f.bottom;
                if (f.box >= 0)
                    d->boxes[f.box].height = d->y - 22 - d->boxes[f.box].y;
                d->y += f.margin;
                d->left = f.left;
                d->right = f.right;
                d->x = d->left;
                d->space = 0;
            }
            if (f.flex_item) {
                BrowserLayoutItem *item = &f.row->items[f.item_index];
                item->height = d->y - f.row->start_y;
                item->root_box = f.box;
                item->glyph_end = d->count;
                item->box_end = d->box_count;
                item->image_end = d->image_count;
                item->anchor_end = d->anchor_count;
                d->y = f.row->start_y;
                d->left = f.row->left;
                d->right = f.row->right;
                d->x = d->left;
                d->line_start = (int)d->count;
                d->line_height = f.row->line_height;
                d->space = 0;
            }
            d->paint = f.paint;
            continue;
        }
        if (f.flex_item) {
            BrowserLayoutItem *item = &f.row->items[f.item_index];
            item->glyph_begin = d->count;
            item->box_begin = d->box_count;
            item->image_begin = d->image_count;
            item->anchor_begin = d->anchor_count;
            d->left = item->x;
            d->right = item->x + item->width;
            d->x = d->left;
            d->y = f.row->start_y;
            d->line_start = (int)d->count;
            d->line_height = f.row->line_height;
            d->space = 0;
        }
        if (!f.skip_sibling && n->next && n != body) {
            if (top == 128) {
                d->truncated = 1;
                break;
            }
            stack[top++] = (struct Frame){.node = n->next, .link = f.link, .paint = f.paint};
        }
        if (hidden(n))
            continue;
        if (n->type == LXB_DOM_NODE_TYPE_TEXT) {
            lxb_dom_character_data_t *c = lxb_dom_interface_character_data(n);
            d->paint = f.paint;
            d->action = 0;
            for (unsigned i = d->action_count; i; i--)
                if (d->actions[i - 1] == n->parent) {
                    d->action = i;
                    break;
                }
            text(d, c->data.data, c->data.length, f.link, f.paint.bold, f.paint.pre);
            continue;
        }
        if (n->type != LXB_DOM_NODE_TYPE_ELEMENT)
            continue;
        BrowserStyle *s = browser_css_style(d, n);
        uintptr_t tag = n->local_name;
        int display = prop(s, C_DISPLAY, block(tag) ? 2 : 1);
        if (display == 0)
            continue;
        if (f.flex_item && display < 2)
            display = 2;
        BrowserPaint paint = f.paint;
        if (tag == LXB_TAG_PRE)
            paint.pre = 1;
        if ((tag >= LXB_TAG_H1 && tag <= LXB_TAG_H6) || tag == LXB_TAG_B || tag == LXB_TAG_STRONG)
            paint.bold = 1;
        if (tag == LXB_TAG_A)
            paint.underline = 1;
        paint.color = (uint32_t)prop(s, C_COLOR, (int)paint.color);
        paint.bold = prop(s, C_WEIGHT, paint.bold);
        paint.size = browser_css_length(prop(s, C_SIZE, paint.size), paint.size, paint.size);
        if (paint.size < 8)
            paint.size = 8;
        if (paint.size > 72)
            paint.size = 72;
        paint.pre = prop(s, C_SPACE, paint.pre);
        paint.underline = prop(s, C_DECORATION, paint.underline);
        paint.italic = prop(s, C_ITALIC, paint.italic);
        paint.align = prop(s, C_ALIGN, paint.align);
        paint.line = browser_css_length(prop(s, C_LINE, paint.line), paint.size, paint.size);
        if (paint.line > 160)
            paint.line = 160;
        struct Frame exit = f;
        exit.exit = 1;
        exit.display = display >= 2;
        exit.left = d->left;
        exit.right = d->right;
        exit.box = -1;
        d->paint = paint;
        if (d->action_count < BROWSER_NODES) {
            d->actions[d->action_count++] = n;
            d->action = d->action_count;
        } else
            d->action = 0;
        if (display >= 2) {
            newline(d, 0);
            int available = d->right - d->left;
            int parent_width = f.flex_item ? (f.row->grid ? f.row->items[f.item_index].area_width
                                                          : f.row->right - f.row->left)
                                           : available;
            int mt = dimension(s, C_MT, 0, parent_width, paint.size),
                ml = dimension(s, C_ML, 0, parent_width, paint.size),
                mr = dimension(s, C_MR, 0, parent_width, paint.size);
            int pt = dimension(s, C_PT, 0, parent_width, paint.size),
                pl = dimension(s, C_PL, 0, parent_width, paint.size),
                pr = dimension(s, C_PR, 0, parent_width, paint.size);
            int border = dimension(s, C_BORDER, 0, parent_width, paint.size);
            if (border > 16)
                border = 16;
            d->y += mt;
            int bx = d->left + ml, by = d->y - 22;
            int bw = available - ml - mr;
            if (bw < 0)
                bw = 0;
            int border_box = prop(s, C_BOX_SIZING, 0);
            if (!f.flex_item && prop(s, C_WIDTH, -1) != -1) {
                int content = dimension(s, C_WIDTH, bw, parent_width, paint.size);
                bw = content + (border_box ? 0 : pl + pr + border * 2);
            }
            int max_width_value = prop(s, C_MAX_WIDTH, -1);
            if (!f.flex_item && max_width_value != -1) {
                int max_content = browser_css_length(max_width_value, parent_width, paint.size);
                int max_box = max_content + (border_box ? 0 : pl + pr + border * 2);
                if (max_content >= 0 && bw > max_box)
                    bw = max_box;
            }
            if (bw < 0)
                bw = 0;
            int min_width = prop(s, C_MIN_WIDTH, -1);
            if (!f.flex_item && min_width != -1) {
                int minimum = dimension(s, C_MIN_WIDTH, 0, parent_width, paint.size) +
                              (border_box ? 0 : pl + pr + border * 2);
                if (bw < minimum)
                    bw = minimum;
            }
            if (bw < pl + pr + border * 2)
                bw = pl + pr + border * 2;
            int free_margin = available - bw - ml - mr;
            if (free_margin > 0) {
                int auto_left = prop(s, C_ML, 0) == -1, auto_right = prop(s, C_MR, 0) == -1;
                if (auto_left)
                    bx += auto_right ? free_margin / 2 : free_margin;
            }
            uint32_t bg = (uint32_t)prop(s, C_BACKGROUND, (int)CSS_CLEAR);
            int radius = dimension(s, C_BORDER_RADIUS, 0, parent_width, paint.size);
            if (radius > bw / 2)
                radius = bw / 2;
            if (radius < border)
                radius = border;
            if ((bg != CSS_CLEAR || border) && d->box_count < BROWSER_BOXES) {
                exit.box = (int)d->box_count;
                d->boxes[d->box_count++] = (BrowserBox){
                    .x = bx,
                    .y = by,
                    .width = bw,
                    .border = border,
                    .radius = radius,
                    .background = bg,
                    .border_color = (uint32_t)prop(s, C_BORDER_COLOR, (int)paint.color),
                    .action = (uint16_t)d->action};
            }
            d->left = bx + pl + border;
            d->right = bx + bw - pr - border;
            if (d->right < d->left)
                d->right = d->left;
            d->x = d->left;
            d->y += pt + border + (paint.size > 20 ? paint.size - 20 : 0);
            exit.start = d->y;
            exit.minheight = dimension(s, C_HEIGHT, 0, parent_width, paint.size);
            int minimum_height = dimension(s, C_MIN_HEIGHT, 0, parent_width, paint.size);
            if (exit.minheight < minimum_height)
                exit.minheight = minimum_height;
            if (border_box) {
                exit.minheight -= pt + dimension(s, C_PB, 0, parent_width, paint.size) + border * 2;
                if (exit.minheight < 0)
                    exit.minheight = 0;
            }
            exit.bottom = dimension(s, C_PB, 0, parent_width, paint.size) + border;
            /* Margin belongs outside the background; applied below via a separate field. */
            exit.margin = dimension(s, C_MB, tag == LXB_TAG_P ? 8 : 0, parent_width, paint.size);
        }
        if (tag == LXB_TAG_BR) {
            newline(d, 1);
            continue;
        }
        size_t len;
        const uint8_t *id = browser_attribute(n, "id", &len);
        if (id && len < 128 && d->anchor_count < 128) {
            copy(d->anchors[d->anchor_count].name, 128, (const char *)id, len);
            d->anchors[d->anchor_count++].y = d->y - 22;
        }
        if (tag == LXB_TAG_A && d->link_count < BROWSER_LINKS) {
            const uint8_t *href = browser_attribute(n, "href", &len);
            char raw[BROWSER_URL];
            if (href && len < BROWSER_URL) {
                copy(raw, sizeof(raw), (const char *)href, len);
                if (!browser_url_resolve(d->base, raw, d->links[d->link_count]))
                    f.link = ++d->link_count;
            }
        }
        if (tag == LXB_TAG_LI)
            text(d, (const uint8_t *)"* ", 2, 0, paint.bold, 0);
        if (tag == LXB_TAG_IMG) {
            unsigned resource;
            for (resource = 0; resource < d->resource_count; resource++)
                if (d->resources[resource].node == n &&
                    d->resources[resource].kind == BROWSER_RESOURCE_IMAGE &&
                    d->resources[resource].pixels)
                    break;
            if (resource < d->resource_count && d->image_count < BROWSER_RESOURCES) {
                uint32_t source_width = d->resources[resource].width;
                uint32_t source_height = d->resources[resource].height;
                int available = d->right - d->left;
                int width_value = prop(s, C_WIDTH, -1), height_value = prop(s, C_HEIGHT, -1);
                int max_width_value = prop(s, C_MAX_WIDTH, -1);
                int max_height_value = prop(s, C_MAX_HEIGHT, -1);
                int image_width = source_width, image_height = source_height;
                if (width_value != -1)
                    image_width = browser_css_length(width_value, available, paint.size);
                if (height_value != -1)
                    image_height = browser_css_length(height_value, available, paint.size);
                if (width_value != -1 && height_value == -1)
                    image_height = image_width * (int)source_height / (int)source_width;
                else if (height_value != -1 && width_value == -1)
                    image_width = image_height * (int)source_width / (int)source_height;
                if (max_width_value != -1) {
                    int max_width = browser_css_length(max_width_value, available, paint.size);
                    if (max_width >= 0 && image_width > max_width) {
                        image_height = image_height * max_width / image_width;
                        image_width = max_width;
                    }
                }
                if (max_height_value != -1) {
                    int max_height = browser_css_length(max_height_value, available, paint.size);
                    if (max_height >= 0 && image_height > max_height) {
                        image_width = image_width * max_height / image_height;
                        image_height = max_height;
                    }
                }
                if (image_width < 1)
                    image_width = 1;
                if (image_height < 1)
                    image_height = 1;
                if (image_width > available) {
                    image_height = image_height * available / image_width;
                    image_width = available;
                }
                if (d->space) {
                    if (d->x != d->left && d->x + advance(d, ' ') + image_width > d->right)
                        newline(d, 0);
                    else if (d->x != d->left)
                        d->x += advance(d, ' ');
                    d->space = 0;
                }
                if (d->x != d->left && d->x + image_width > d->right)
                    newline(d, 0);
                d->images[d->image_count++] =
                    (BrowserImage){.x = d->x,
                                   .y = d->y,
                                   .width = image_width,
                                   .height = image_height,
                                   .source_width = source_width,
                                   .source_height = source_height,
                                   .pixels = d->resources[resource].pixels,
                                   .link = (uint16_t)f.link,
                                   .action = (uint16_t)d->action};
                d->x += image_width;
                if (d->line_height < image_height)
                    d->line_height = image_height;
            } else {
                const uint8_t *alt = browser_attribute(n, "alt", &len);
                text(d, (const uint8_t *)"[Image: ", 8, f.link, 0, 0);
                if (alt)
                    text(d, alt, len, f.link, 0, 0);
                text(d, (const uint8_t *)"] ", 2, f.link, 0, 0);
            }
        }
        if (tag == LXB_TAG_INPUT)
            text(d, (const uint8_t *)"[Input] ", 8, 0, 0, 0);
        if (tag == LXB_TAG_TD || tag == LXB_TAG_TH)
            d->space = 1;
        if (display == 4 || display == 5) {
            BrowserLayout *flex =
                display == 5 ? browser_grid_plan(d, n, paint) : browser_flex_plan(d, n, paint);
            if (flex) {
                if (top + flex->count + 1 <= 128) {
                    exit.container = flex;
                    stack[top++] = exit;
                    for (unsigned i = flex->count; i; i--)
                        stack[top++] = (struct Frame){.node = flex->items[i - 1].node,
                                                      .link = f.link,
                                                      .paint = paint,
                                                      .row = flex,
                                                      .item_index = i - 1,
                                                      .flex_item = 1,
                                                      .skip_sibling = 1};
                    continue;
                }
                kfree(flex);
                d->truncated = 1;
                break;
            }
        }
        if (top + 2 > 128) {
            d->truncated = 1;
            break;
        }
        stack[top++] = exit;
        if (n->first_child)
            stack[top++] = (struct Frame){.node = n->first_child, .link = f.link, .paint = paint};
    }
    align_line(d);
    d->height = d->y + 20;
    for (unsigned i = 0; i < top; i++)
        if (stack[i].container)
            kfree(stack[i].container);
    kfree(stack);
}
const BrowserBox *browser_document_boxes(BrowserDocument *d, unsigned *count) {
    *count = d ? d->box_count : 0;
    return d ? d->boxes : NULL;
}
const BrowserImage *browser_document_images(BrowserDocument *d, unsigned *count) {
    *count = d ? d->image_count : 0;
    return d ? d->images : NULL;
}
int browser_document_tick(BrowserDocument *d) { return d ? browser_script_tick(d) : 0; }
int browser_document_click(BrowserDocument *d, unsigned action) {
    return d && action && action <= d->action_count
               ? browser_script_click(d, d->actions[action - 1])
               : 0;
}
const char *browser_document_warning(BrowserDocument *d) { return d ? d->warning : ""; }
int browser_document_eval(BrowserDocument *d, const char *script) {
    return browser_script_eval(d, script, strlen(script));
}
const BrowserGlyph *browser_document_glyphs(BrowserDocument *d, unsigned *count) {
    *count = d ? d->count : 0;
    return d ? d->glyphs : NULL;
}
const char *browser_document_title(BrowserDocument *d) { return d ? d->title : "Browser"; }
const char *browser_document_link(BrowserDocument *d, unsigned link) {
    return d && link && link <= d->link_count ? d->links[link - 1] : NULL;
}
int browser_document_height(BrowserDocument *d) { return d ? d->height : 0; }
int browser_document_truncated(BrowserDocument *d) { return d && d->truncated; }
int browser_document_anchor(BrowserDocument *d, const char *fragment) {
    if (d)
        for (unsigned i = 0; i < d->anchor_count; i++)
            if (!strcmp(d->anchors[i].name, fragment))
                return d->anchors[i].y;
    return 0;
}
