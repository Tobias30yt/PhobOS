#include "internal.h"
#include "memory.h"
#include <stdio.h>
#include <string.h>

static int prop(BrowserStyle *s, int p, int fallback) {
    return s && (s->mask & (1ull << p)) && s->value[p] != -2 ? s->value[p] : fallback;
}
static int px(int v, int parent, int font) {
    int n = browser_css_length(v, parent, font);
    return n < 0 ? 0 : n > 4096 ? 4096 : n;
}
static BrowserTracks *tracks(BrowserStyle *s, int p) {
    return s && (s->mask & (1ull << p)) ? &s->grid[p - C_GRID_COLUMNS] : NULL;
}
static BrowserTrack track_at(BrowserTracks *explicit, BrowserTracks *implicit, unsigned index) {
    if (explicit && index < explicit->count)
        return explicit->track[index];
    unsigned first = explicit ? explicit->count : 0;
    if (implicit && implicit->count)
        return implicit->track[(index - first) % implicit->count];
    return (BrowserTrack){-1, -1};
}
static int line_number(int v, int count) {
    return v <= -1001 && v > -CSS_GRID_SPAN ? count + 2 + v + 1000 : v;
}
static void placement(BrowserStyle *s, int property, int tracks, int *start, int *span) {
    int a = prop(s, property, 0), b = prop(s, property + 1, 0);
    int sa = a < -CSS_GRID_SPAN ? -a - CSS_GRID_SPAN : 0,
        sb = b < -CSS_GRID_SPAN ? -b - CSS_GRID_SPAN : 0;
    a = sa ? 0 : line_number(a, tracks);
    b = sb ? 0 : line_number(b, tracks);
    *span = sb ? sb : sa ? sa : 1;
    *start = -1;
    if (a > 0 && b > 0) {
        if (b < a) {
            int t = a;
            a = b;
            b = t;
        }
        *span = b > a ? b - a : 1;
        *start = a - 1;
    } else if (a > 0)
        *start = a - 1;
    else if (b > 0)
        *start = b - 1 - *span;
    if (*start < -1)
        *start = -1;
}
static int vacant(uint16_t occupied[64], int row, int col, int rs, int cs, int columns) {
    if (row < 0 || col < 0 || row + rs > 64 || col + cs > columns)
        return 0;
    unsigned mask = ((1u << cs) - 1u) << col;
    for (int r = row; r < row + rs; r++)
        if (occupied[r] & mask)
            return 0;
    return 1;
}
static void occupy(uint16_t occupied[64], BrowserLayoutItem *item) {
    unsigned mask = ((1u << item->col_span) - 1u) << item->column;
    for (int r = item->line; r < item->line + item->row_span; r++)
        occupied[r] |= (uint16_t)mask;
}
/* Fractional tracks freeze at their minimum before remaining fr space is split.
 * Content contributions are supplied separately, after measuring the children. */
static void size_tracks(BrowserTrack *track, int *sizes, unsigned count, int available, int gap,
                        int font, int definite, int stretch) {
    int limits[64], weights[64], fixed = gap * (int)(count - 1), total_weight = 0;
    for (unsigned i = 0; i < count; i++) {
        int min = track[i].min, max = track[i].max;
        if (min >= 0 || min <= -10000) {
            int n = px(min, available, font);
            if (sizes[i] < n)
                sizes[i] = n;
        }
        limits[i] = max >= CSS_FR                 ? 65536
                    : (max >= 0 || max <= -10000) ? px(max, available, font)
                                                  : 65536;
        if (max == -3 || max == -4)
            limits[i] = sizes[i];
        if (limits[i] < sizes[i])
            limits[i] = sizes[i];
        weights[i] = max >= CSS_FR ? max - CSS_FR : 0;
        if (weights[i])
            total_weight += weights[i];
        else
            fixed += sizes[i];
    }
    if (!definite)
        for (unsigned i = 0; i < count; i++)
            if (limits[i] < 65536)
                sizes[i] = limits[i];
    if (total_weight) {
        if (!definite) {
            int64_t unit = 0;
            for (unsigned i = 0; i < count; i++)
                if (weights[i]) {
                    int64_t n = ((int64_t)sizes[i] * 1000 + weights[i] - 1) / weights[i];
                    if (n > unit)
                        unit = n;
                }
            for (unsigned i = 0; i < count; i++)
                if (weights[i]) {
                    int64_t expanded = unit * weights[i] / 1000;
                    /* Extreme fr ratios must not overflow layout coordinates. */
                    int bounded = expanded > 65536 ? 65536 : (int)expanded;
                    if (bounded > sizes[i])
                        sizes[i] = bounded;
                }
        } else
            for (unsigned pass = 0; pass <= count; pass++) {
                int free = available - fixed;
                if (free < 0)
                    free = 0;
                int denominator = total_weight < 1000 ? 1000 : total_weight, changed = 0;
                for (unsigned i = 0; i < count; i++)
                    if (weights[i] &&
                        (int64_t)free * weights[i] < (int64_t)sizes[i] * denominator) {
                        fixed += sizes[i];
                        total_weight -= weights[i];
                        weights[i] = 0;
                        changed = 1;
                    }
                if (changed)
                    continue;
                int64_t rem = 0;
                for (unsigned i = 0; i < count; i++)
                    if (weights[i]) {
                        int64_t scaled = (int64_t)free * weights[i] + rem;
                        sizes[i] = (int)(scaled / denominator);
                        rem = scaled % denominator;
                    }
                break;
            }
    } else if (definite) {
        int free = available - fixed;
        for (unsigned pass = 0; free > 0 && pass < count; pass++) {
            unsigned eligible = 0;
            for (unsigned i = 0; i < count; i++)
                if (sizes[i] < limits[i] && track[i].max < CSS_FR &&
                    (track[i].max != -1 || stretch))
                    eligible++;
            if (!eligible)
                break;
            int remaining = free;
            for (unsigned i = 0; i < count; i++)
                if (sizes[i] < limits[i] && track[i].max < CSS_FR &&
                    (track[i].max != -1 || stretch)) {
                    int add = remaining / (int)eligible;
                    remaining -= add;
                    eligible--;
                    if (add > limits[i] - sizes[i])
                        add = limits[i] - sizes[i];
                    sizes[i] += add;
                    free -= add;
                }
        }
    }
}
static void contribution(BrowserTrack *tracks, int *sizes, int first, int span, int amount,
                         int gap) {
    int used = gap * (span - 1);
    unsigned eligible = 0;
    for (int i = first; i < first + span; i++) {
        used += sizes[i];
        if (tracks[i].min == -1 || tracks[i].min == -3 || tracks[i].min == -4)
            eligible++;
    }
    if (used >= amount || !eligible)
        return;
    int free = amount - used;
    for (int i = first; i < first + span; i++)
        if (tracks[i].min == -1 || tracks[i].min == -3 || tracks[i].min == -4) {
            int add = free / (int)eligible;
            free -= add;
            eligible--;
            sizes[i] += add;
        }
}
BrowserLayout *browser_grid_plan(BrowserDocument *d, lxb_dom_node_t *node, BrowserPaint paint) {
    BrowserLayout *f = browser_layout_children(d, node, paint);
    if (!f)
        return NULL;
    f->grid = 1;
    f->font = paint.size;
    BrowserStyle *s = browser_css_style(d, node);
    f->definite_height = prop(s, C_HEIGHT, -1) != -1;
    f->row_align = prop(s, C_ALIGN_CONTENT, 6);
    BrowserTracks *cols = tracks(s, C_GRID_COLUMNS), *rows = tracks(s, C_GRID_ROWS);
    BrowserTracks expanded = {0};
    if (cols && cols->auto_repeat) {
        int minimum = px(cols->track[0].min, f->right - f->left, paint.size);
        if (cols->track[0].max >= 0 && cols->track[0].max < CSS_FR) {
            int maximum = px(cols->track[0].max, f->right - f->left, paint.size);
            if (maximum > minimum)
                minimum = maximum;
        }
        if (minimum < 1)
            minimum = 1;
        unsigned count = (unsigned)((f->right - f->left + f->gap) / (minimum + f->gap));
        if (!count)
            count = 1;
        if (count > 16)
            count = 16;
        expanded.count = count;
        expanded.auto_repeat = cols->auto_repeat;
        for (unsigned i = 0; i < count; i++)
            expanded.track[i] = cols->track[0];
        cols = &expanded;
    }
    unsigned columns = cols && cols->count ? cols->count : 1;
    f->lines = rows ? rows->count : 0;
    uint16_t occupied[64] = {0};
    for (unsigned i = 0; i < f->count; i++) {
        BrowserLayoutItem *v = &f->items[i];
        BrowserStyle *item = browser_css_style(d, v->node);
        placement(item, C_GRID_COL_START, cols ? (int)cols->count : 0, &v->column, &v->col_span);
        placement(item, C_GRID_ROW_START, rows ? (int)rows->count : 0, &v->line, &v->row_span);
        if (v->col_span > 16 || v->row_span > 64 || v->column + v->col_span > 16 ||
            v->line + v->row_span > 64)
            goto limit;
        unsigned required =
            v->column < 0 ? (unsigned)v->col_span : (unsigned)(v->column + v->col_span);
        if (columns < required)
            columns = required;
    }
    /* Explicit items reserve cells before auto-placement, regardless of DOM order. */
    for (unsigned i = 0; i < f->count; i++)
        if (f->items[i].column >= 0 && f->items[i].line >= 0)
            occupy(occupied, &f->items[i]);
    /* Definite rows precede the remaining row-major placement pass. */
    int cursor_row = 0, cursor_col = 0, dense = prop(s, C_GRID_FLOW, 0);
    for (unsigned pass = 0; pass < 2; pass++)
        for (unsigned i = 0; i < f->count; i++) {
            BrowserLayoutItem *v = &f->items[i];
            int row = v->line, col = v->column;
            if (row >= 0 && col >= 0)
                continue;
            if ((pass == 0) != (row >= 0))
                continue;
            int r = row >= 0 ? row
                    : dense  ? 0
                             : cursor_row,
                c = col >= 0            ? col
                    : row >= 0 || dense ? 0
                                        : cursor_col;
            if (row < 0 && col >= 0 && !dense && col < cursor_col)
                r++;
            while (!vacant(occupied, r, c, v->row_span, v->col_span, (int)columns)) {
                if (col >= 0)
                    r++;
                else {
                    c++;
                    if (c + v->col_span > (int)columns) {
                        if (row >= 0)
                            goto limit;
                        c = 0;
                        r++;
                    }
                }
                if (r + v->row_span > 64)
                    goto limit;
            }
            v->line = r;
            v->column = c;
            occupy(occupied, v);
            if (row < 0) {
                cursor_row = r;
                cursor_col = c;
            }
        }
    for (unsigned i = 0; i < f->count; i++) {
        unsigned end = (unsigned)(f->items[i].line + f->items[i].row_span);
        if (end > f->lines)
            f->lines = end;
    }
    BrowserTrack ct[16];
    int widths[16] = {0}, x[16];
    int available = f->right - f->left;
    for (unsigned i = 0; i < columns; i++) {
        ct[i] = track_at(cols, tracks(s, C_GRID_AUTO_COLUMNS), i);
        if (ct[i].min >= 0 || ct[i].min <= -10000)
            widths[i] = px(ct[i].min, available, paint.size);
    }
    for (unsigned i = 0; i < f->lines; i++)
        f->rows[i] = track_at(rows, tracks(s, C_GRID_AUTO_ROWS), i);
    for (unsigned span = 1; span <= columns; span++)
        for (unsigned i = 0; i < f->count; i++) {
            BrowserLayoutItem *v = &f->items[i];
            if (v->col_span != (int)span)
                continue;
            BrowserStyle *item = browser_css_style(d, v->node);
            int font = px(prop(item, C_SIZE, paint.size), paint.size, paint.size);
            int outer = px(prop(item, C_PL, 0), available, font) +
                        px(prop(item, C_PR, 0), available, font) +
                        2 * px(prop(item, C_BORDER, 0), available, font);
            int w = prop(item, C_WIDTH, -1), natural = browser_intrinsic_width(d, v->node, font, 0);
            if (v->col_span == 1 && ct[v->column].min == -3)
                natural = browser_intrinsic_width(d, v->node, font, 1);
            if (w == -1 && v->col_span == 1 && ct[v->column].max >= CSS_FR)
                natural = prop(item, C_MIN_WIDTH, -1) == 0
                              ? 0
                              : browser_intrinsic_width(d, v->node, font, 1);
            if (w != -1)
                natural = px(w, available, font) - (prop(item, C_BOX_SIZING, 0) ? outer : 0);
            contribution(ct, widths, v->column, v->col_span, natural + outer, f->gap);
        }
    unsigned active = columns;
    unsigned char collapsed[16] = {0};
    if (cols && cols->auto_repeat == 1) {
        for (unsigned c = 0; c < columns; c++) {
            int occupied_column = 0;
            for (unsigned i = 0; i < f->count; i++)
                if ((int)c >= f->items[i].column &&
                    (int)c < f->items[i].column + f->items[i].col_span)
                    occupied_column = 1;
            if (!occupied_column) {
                collapsed[c] = 1;
                active--;
                ct[c] = (BrowserTrack){0, 0};
                widths[c] = 0;
            }
        }
    }
    /* Collapsed auto-fit gutters do not consume free space. */
    int recovered = f->gap * (int)(columns - (active ? active : 1));
    size_tracks(ct, widths, columns, available + recovered, f->gap, paint.size, 1,
                prop(s, C_JUSTIFY, 6) == 6);
    int used = f->gap * (int)(active ? active - 1 : 0);
    for (unsigned i = 0; i < columns; i++)
        used += widths[i];
    int offset, extra;
    browser_layout_spacing(available - used, f->justify, active ? active : 1, &offset, &extra);
    int cursor = f->left + offset;
    unsigned seen = 0;
    for (unsigned i = 0; i < columns; i++) {
        if (!collapsed[i] && seen)
            cursor += f->gap + extra;
        x[i] = cursor;
        cursor += widths[i];
        if (!collapsed[i])
            seen++;
    }
    for (unsigned i = 0; i < f->count; i++) {
        BrowserLayoutItem *v = &f->items[i];
        BrowserStyle *item = browser_css_style(d, v->node);
        int area = (f->gap + extra) * (v->col_span - 1);
        for (int c = v->column; c < v->column + v->col_span; c++)
            area += widths[c];
        v->area_width = area;
        int font = px(prop(item, C_SIZE, paint.size), paint.size, paint.size);
        int padding = px(prop(item, C_PL, 0), area, font) + px(prop(item, C_PR, 0), area, font) +
                      2 * px(prop(item, C_BORDER, 0), area, font);
        int margin = px(prop(item, C_ML, 0), area, font) + px(prop(item, C_MR, 0), area, font),
            border_box = prop(item, C_BOX_SIZING, 0);
        int align = prop(item, C_JUSTIFY_SELF, prop(s, C_JUSTIFY_ITEMS, 0));
        if (align < 0)
            align = prop(s, C_JUSTIFY_ITEMS, 0);
        int w = prop(item, C_WIDTH, -1);
        v->width = w != -1      ? px(w, area, font) + (border_box ? 0 : padding) + margin
                   : align == 0 ? area
                                : browser_intrinsic_width(d, v->node, font, 0) + padding + margin;
        int max = prop(item, C_MAX_WIDTH, -1), min = prop(item, C_MIN_WIDTH, -1);
        if (max != -1) {
            int n = px(max, area, font) + (border_box ? 0 : padding) + margin;
            if (v->width > n)
                v->width = n;
        }
        if (min != -1) {
            int n = px(min, area, font) + (border_box ? 0 : padding) + margin;
            if (v->width < n)
                v->width = n;
        }
        if (v->width < padding + margin)
            v->width = padding + margin;
        v->x = x[v->column] + (align == 1   ? (area - v->width) / 2
                               : align == 2 ? area - v->width
                                            : 0);
        v->align = prop(item, C_ALIGN_SELF, prop(s, C_ALIGN_ITEMS, 0));
        if (v->align < 0)
            v->align = prop(s, C_ALIGN_ITEMS, 0);
        v->auto_height = prop(item, C_HEIGHT, -1) == -1;
        v->root_box = -1;
    }
    return f;
limit:
    snprintf(d->warning, sizeof(d->warning),
             "Grid placement limit reached (16 columns / 64 rows).");
    kfree(f);
    return NULL;
}
int browser_grid_finish(BrowserDocument *d, BrowserLayout *f) {
    if (!f->lines)
        return f->start_y + f->height;
    int heights[64] = {0}, y[64];
    for (unsigned i = 0; i < f->lines; i++)
        if (f->rows[i].min >= 0 || f->rows[i].min <= -10000)
            heights[i] = px(f->rows[i].min, f->height, f->font);
    for (unsigned span = 1; span <= f->lines; span++)
        for (unsigned i = 0; i < f->count; i++) {
            BrowserLayoutItem *v = &f->items[i];
            if (v->row_span == (int)span)
                contribution(f->rows, heights, v->line, v->row_span, v->height, f->row_gap);
        }
    size_tracks(f->rows, heights, f->lines, f->height, f->row_gap, f->font, f->definite_height,
                f->row_align == 6);
    int used = f->row_gap * (int)(f->lines - 1);
    for (unsigned i = 0; i < f->lines; i++)
        used += heights[i];
    int offset, extra;
    browser_layout_spacing(f->height - used, f->row_align, f->lines, &offset, &extra);
    int cursor = offset;
    for (unsigned i = 0; i < f->lines; i++) {
        y[i] = cursor;
        cursor += heights[i] + f->row_gap + extra;
    }
    for (unsigned i = 0; i < f->count; i++) {
        BrowserLayoutItem *v = &f->items[i];
        int area = (f->row_gap + extra) * (v->row_span - 1);
        for (int r = v->line; r < v->line + v->row_span; r++)
            area += heights[r];
        int free = area - v->height, shift = v->align == 1 ? free / 2 : v->align == 2 ? free : 0;
        browser_layout_move(d, v, y[v->line] + shift);
        if (v->align == 0 && v->auto_height && free > 0 && v->root_box >= 0)
            d->boxes[v->root_box].height += free;
    }
    return f->start_y + (used > f->height ? used : f->height);
}
