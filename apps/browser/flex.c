#include "internal.h"
#include "memory.h"
#include <string.h>

static int prop(BrowserStyle *s, int p, int fallback) {
    return s && (s->mask & (1ull << p)) && s->value[p] != -2 ? s->value[p] : fallback;
}
static int length(BrowserStyle *s, int p, int fallback, int parent, int font) {
    int v = browser_css_length(prop(s, p, fallback), parent, font);
    return v < 0 ? 0 : v > 4096 ? 4096 : v;
}
static int clamp(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
/* Bounded max-content/min-content measurement for the existing text flow renderer. */
int browser_intrinsic_width(BrowserDocument *d, lxb_dom_node_t *node, int font, int minimum) {
    int line = 0, maximum = 0, space = 0;
    unsigned visited = 0;
    for (lxb_dom_node_t *n = node; n && visited++ < 4096; n = browser_next_node(n, node)) {
        if (n->type != LXB_DOM_NODE_TYPE_TEXT)
            continue;
        const lexbor_str_t *text = &lxb_dom_interface_character_data(n)->data;
        const uint8_t *p = text->data, *end = p + text->length;
        while (p < end) {
            uint32_t c = browser_utf8_decode(&p, end);
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f') {
                if (minimum) {
                    if (line > maximum)
                        maximum = line;
                    line = 0;
                } else
                    space = 1;
                continue;
            }
            if (space && line)
                line += d->measure(' ') * font / 20;
            space = 0;
            int width = d->measure(c) * font / 20;
            line += width > 0 ? width : 1;
            if (line > 4096)
                line = 4096;
        }
    }
    return line > maximum ? line : maximum;
}
/* Freeze items at min/max constraints, then redistribute remaining free space. */
static void distribute(BrowserLayoutItem *items, unsigned first, unsigned end, int available,
                       int gap) {
    int hypothetical = gap * (int)(end - first - 1);
    unsigned char frozen[64] = {0};
    int violation[64] = {0};
    for (unsigned i = first; i < end; i++)
        hypothetical += items[i].width;
    int grow = hypothetical < available;
    int initial_free = available - gap * (int)(end - first - 1);
    for (unsigned i = first; i < end; i++) {
        BrowserLayoutItem *v = &items[i];
        frozen[i] =
            !(grow ? v->grow : v->shrink) || (grow ? v->basis > v->width : v->basis < v->width);
        initial_free -= frozen[i] ? v->width : v->basis;
    }
    for (unsigned pass = 0; pass <= end - first; pass++) {
        int used = gap * (int)(end - first - 1), factors = 0;
        int64_t weight = 0;
        for (unsigned i = first; i < end; i++) {
            BrowserLayoutItem *v = &items[i];
            used += frozen[i] ? v->width : v->basis;
            if (!frozen[i]) {
                factors += grow ? v->grow : v->shrink;
                weight += grow ? v->grow : (int64_t)v->shrink * (v->basis - v->outer);
            }
        }
        int free = available - used, total_violation = 0;
        int64_t remainder = 0;
        if (factors < 1000) {
            int partial = (int)((int64_t)initial_free * factors / 1000);
            if ((partial < 0 ? -partial : partial) < (free < 0 ? -free : free))
                free = partial;
        }
        for (unsigned i = first; i < end; i++)
            if (!frozen[i]) {
                BrowserLayoutItem *v = &items[i];
                int64_t w = grow ? v->grow : (int64_t)v->shrink * (v->basis - v->outer);
                int adjustment = 0;
                if (weight) {
                    int64_t scaled = (int64_t)free * w + remainder;
                    adjustment = (int)(scaled / weight);
                    remainder = scaled % weight;
                }
                int wanted = v->basis + adjustment;
                v->width = clamp(wanted, v->minimum, v->maximum);
                violation[i] = v->width - wanted;
                total_violation += violation[i];
            }
        if (!total_violation)
            break;
        for (unsigned i = first; i < end; i++)
            if (!frozen[i] && (total_violation > 0 ? violation[i] > 0 : violation[i] < 0))
                frozen[i] = 1;
    }
}
void browser_layout_spacing(int free, int justify, unsigned count, int *offset, int *extra) {
    *offset = *extra = 0;
    if (free < 0)
        free = 0;
    if (justify == 1)
        *offset = free / 2;
    else if (justify == 2)
        *offset = free;
    else if (justify == 3 && count > 1)
        *extra = free / (int)(count - 1);
    else if (justify == 4) {
        *extra = free / (int)count;
        *offset = *extra / 2;
    } else if (justify == 5) {
        *extra = free / (int)(count + 1);
        *offset = *extra;
    }
}
BrowserLayout *browser_layout_children(BrowserDocument *d, lxb_dom_node_t *node,
                                       BrowserPaint paint) {
    BrowserStyle *s = browser_css_style(d, node);
    BrowserLayout *f = kcalloc(1, sizeof(*f));
    if (!f)
        return NULL;
    f->left = d->left;
    f->right = d->right;
    f->start_y = d->y;
    f->line_height = d->line_height;
    int available = f->right - f->left;
    f->direction = prop(s, C_FLEX_DIRECTION, 0);
    f->justify = prop(s, C_JUSTIFY, 0);
    f->gap = length(s, C_GAP, 0, available, paint.size);
    f->row_gap = length(s, C_ROW_GAP, 0, available, paint.size);
    f->height = length(s, C_HEIGHT, 0, available, paint.size);
    if (prop(s, C_BOX_SIZING, 0)) {
        f->height -= length(s, C_PT, 0, available, paint.size) +
                     length(s, C_PB, 0, available, paint.size) +
                     2 * length(s, C_BORDER, 0, available, paint.size);
        if (f->height < 0)
            f->height = 0;
    }
    for (lxb_dom_node_t *n = node->first_child; n; n = n->next) {
        if (n->type == LXB_DOM_NODE_TYPE_TEXT) {
            const lexbor_str_t *t = &lxb_dom_interface_character_data(n)->data;
            for (size_t k = 0; k < t->length; k++)
                if (t->data[k] > ' ') {
                    kfree(f);
                    return NULL;
                }
            continue;
        }
        if (n->type != LXB_DOM_NODE_TYPE_ELEMENT)
            continue;
        BrowserStyle *item = browser_css_style(d, n);
        if (prop(item, C_DISPLAY, 2) == 0 ||
            lxb_dom_element_attr_by_name(lxb_dom_interface_element(n), (const lxb_char_t *)"hidden",
                                         6) ||
            n->local_name == LXB_TAG_SCRIPT || n->local_name == LXB_TAG_STYLE ||
            n->local_name == LXB_TAG_TEMPLATE || n->local_name == LXB_TAG_HEAD ||
            n->local_name == LXB_TAG_IFRAME || n->local_name == LXB_TAG_SVG)
            continue;
        if (f->count == 64) {
            kfree(f);
            return NULL;
        }
        unsigned pos = f->count++;
        while (pos && prop(browser_css_style(d, f->items[pos - 1].node), C_ORDER, 0) >
                          prop(item, C_ORDER, 0)) {
            f->items[pos] = f->items[pos - 1];
            pos--;
        }
        f->items[pos].node = n;
    }
    return f;
}
BrowserLayout *browser_flex_plan(BrowserDocument *d, lxb_dom_node_t *node, BrowserPaint paint) {
    BrowserLayout *f = browser_layout_children(d, node, paint);
    if (!f)
        return NULL;
    if (!f->count) {
        kfree(f);
        return NULL;
    }
    BrowserStyle *s = browser_css_style(d, node);
    int available = f->right - f->left;
    for (unsigned i = 0; i < f->count; i++) {
        BrowserLayoutItem *v = &f->items[i];
        BrowserStyle *item = browser_css_style(d, v->node);
        int font = browser_css_length(prop(item, C_SIZE, paint.size), paint.size, paint.size);
        font = clamp(font, 8, 72);
        int border = length(item, C_BORDER, 0, available, font) * 2;
        int padding = length(item, C_PL, 0, available, font) +
                      length(item, C_PR, 0, available, font) + border;
        int margin =
            length(item, C_ML, 0, available, font) + length(item, C_MR, 0, available, font);
        int outer = padding + margin, border_box = prop(item, C_BOX_SIZING, 0);
        int w = prop(item, C_BASIS, prop(item, C_WIDTH, -1));
        if (w == -1)
            w = prop(item, C_WIDTH, -1);
        int natural = browser_intrinsic_width(d, v->node, font, 0);
        int basis =
            w == -1 ? natural : browser_css_length(w, available, font) - (border_box ? padding : 0);
        v->basis = (basis > 0 ? basis : 0) + outer;
        v->outer = outer;
        int min = prop(item, C_MIN_WIDTH, -1), max = prop(item, C_MAX_WIDTH, -1);
        v->minimum =
            (min == -1 ? browser_intrinsic_width(d, v->node, font, 1)
                       : browser_css_length(min, available, font) - (border_box ? padding : 0)) +
            outer;
        if (w != -1 && min == -1 && v->minimum > v->basis)
            v->minimum = v->basis;
        if (v->minimum < outer)
            v->minimum = outer;
        v->maximum = max == -1
                         ? 65536
                         : browser_css_length(max, available, font) + (border_box ? margin : outer);
        if (v->maximum < v->minimum)
            v->maximum = v->minimum;
        v->grow = prop(item, C_GROW, 0);
        v->shrink = prop(item, C_SHRINK, 1000);
        v->width = clamp(v->basis, v->minimum, v->maximum);
        v->align = prop(item, C_ALIGN_SELF, -1);
        if (v->align < 0)
            v->align = prop(s, C_ALIGN_ITEMS, 0);
        v->auto_height = prop(item, C_HEIGHT, -1) == -1;
        v->root_box = -1;
        if (f->direction & 1) {
            int cross = prop(item, C_WIDTH, -1);
            v->width = cross == -1 && v->align == 0
                           ? available
                           : clamp(cross == -1 ? natural + outer
                                               : browser_css_length(cross, available, font) +
                                                     (border_box ? margin : outer),
                                   v->minimum, v->maximum);
            v->x = f->left + (v->align == 1   ? (available - v->width) / 2
                              : v->align == 2 ? available - v->width
                                              : 0);
        }
    }
    if (f->direction & 1) {
        f->lines = 1;
        return f;
    }
    unsigned first = 0;
    int wrap = prop(s, C_WRAP, 0);
    while (first < f->count) {
        unsigned end = first;
        int occupied = 0;
        do {
            int size = clamp(f->items[end].basis, f->items[end].minimum, f->items[end].maximum);
            if (wrap && end > first && occupied + f->gap + size > available)
                break;
            occupied += (end > first ? f->gap : 0) + size;
            end++;
        } while (end < f->count);
        distribute(f->items, first, end, available, f->gap);
        occupied = f->gap * (int)(end - first - 1);
        for (unsigned i = first; i < end; i++)
            occupied += f->items[i].width;
        int offset, extra;
        browser_layout_spacing(available - occupied, f->justify, end - first, &offset, &extra);
        int cursor = f->left + offset;
        for (unsigned i = first; i < end; i++) {
            BrowserLayoutItem *v = &f->items[i];
            v->line = (int)f->lines;
            v->x = f->direction == 2 ? f->right - (cursor - f->left) - v->width : cursor;
            cursor += v->width + f->gap + extra;
        }
        f->lines++;
        first = end;
    }
    return f;
}
void browser_layout_move(BrowserDocument *d, BrowserLayoutItem *v, int dy) {
    for (unsigned i = v->glyph_begin; i < v->glyph_end; i++)
        d->glyphs[i].y += dy;
    for (unsigned i = v->box_begin; i < v->box_end; i++)
        d->boxes[i].y += dy;
    for (unsigned i = v->image_begin; i < v->image_end; i++)
        d->images[i].y += dy;
    for (unsigned i = v->anchor_begin; i < v->anchor_end; i++)
        d->anchors[i].y += dy;
}
int browser_flex_finish(BrowserDocument *d, BrowserLayout *f) {
    int heights[64] = {0}, offsets[64] = {0};
    int total = 0;
    if (f->direction & 1) {
        int sum = f->row_gap * (int)(f->count - 1);
        for (unsigned i = 0; i < f->count; i++)
            sum += f->items[i].height;
        int offset, extra;
        browser_layout_spacing(f->height - sum, f->justify, f->count, &offset, &extra);
        total = sum > f->height ? sum : f->height;
        int cursor = f->direction == 3 ? total - offset : offset;
        for (unsigned i = 0; i < f->count; i++) {
            BrowserLayoutItem *v = &f->items[i];
            if (f->direction == 3) {
                cursor -= v->height;
                browser_layout_move(d, v, cursor);
                cursor -= f->row_gap + extra;
            } else {
                browser_layout_move(d, v, cursor);
                cursor += v->height + f->row_gap + extra;
            }
        }
        return f->start_y + total;
    }
    for (unsigned i = 0; i < f->count; i++)
        if (f->items[i].height > heights[f->items[i].line])
            heights[f->items[i].line] = f->items[i].height;
    if (f->lines == 1 && heights[0] < f->height)
        heights[0] = f->height;
    for (unsigned i = 0; i < f->lines; i++) {
        offsets[i] = total;
        total += heights[i];
        if (i + 1 < f->lines)
            total += f->row_gap;
    }
    for (unsigned i = 0; i < f->count; i++) {
        BrowserLayoutItem *v = &f->items[i];
        int free = heights[v->line] - v->height;
        int shift = v->align == 1 ? free / 2 : v->align == 2 ? free : 0;
        browser_layout_move(d, v, offsets[v->line] + shift);
        if (v->align == 0 && v->auto_height && v->root_box >= 0)
            d->boxes[v->root_box].height += free;
    }
    return f->start_y + total;
}
