#include "internal.h"
#include "lexbor/css/css.h"
#include "lexbor/selectors/selectors.h"
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Only properties implemented by the renderer are accepted into the cascade. */
static const char *names[C_COUNT] = {"color",
                                     "background-color",
                                     "font-size",
                                     "font-weight",
                                     "display",
                                     "white-space",
                                     "margin-top",
                                     "margin-right",
                                     "margin-bottom",
                                     "margin-left",
                                     "padding-top",
                                     "padding-right",
                                     "padding-bottom",
                                     "padding-left",
                                     "width",
                                     "height",
                                     "line-height",
                                     "text-decoration-line",
                                     "text-align",
                                     "border-width",
                                     "border-color",
                                     "border-radius",
                                     "font-style",
                                     "max-width",
                                     "max-height",
                                     "justify-content",
                                     "flex-direction",
                                     "column-gap",
                                     "box-sizing",
                                     "min-width",
                                     "min-height",
                                     "flex-grow",
                                     "flex-shrink",
                                     "flex-basis",
                                     "flex-wrap",
                                     "align-items",
                                     "align-self",
                                     "order",
                                     "row-gap",
                                     "grid-template-columns",
                                     "grid-template-rows",
                                     "grid-auto-rows",
                                     "grid-auto-columns",
                                     "grid-column-start",
                                     "grid-column-end",
                                     "grid-row-start",
                                     "grid-row-end",
                                     "justify-items",
                                     "justify-self",
                                     "align-content",
                                     "grid-auto-flow"};
typedef struct {
    char text[256];
    size_t length;
} Output;
static lxb_status_t collect(const lxb_char_t *data, size_t n, void *opaque) {
    Output *o = opaque;
    if (n >= sizeof(o->text) - o->length)
        return LXB_STATUS_ERROR_SMALL_BUFFER;
    memcpy(o->text + o->length, data, n);
    o->length += n;
    o->text[o->length] = 0;
    return LXB_STATUS_OK;
}
static int color(const char *v, uint32_t *out) {
    if (!strcmp(v, "transparent")) {
        *out = CSS_CLEAR;
        return 1;
    }
    if (!strcmp(v, "currentcolor")) {
        *out = CSS_THEME;
        return 1;
    }
    if (*v == '#') {
        size_t n = strlen(++v);
        char *end;
        unsigned long hex = strtoul(v, &end, 16);
        if (*end)
            return 0;
        if (n == 3) {
            *out = ((hex >> 8) & 15) * 0x110000 + ((hex >> 4) & 15) * 0x1100 + (hex & 15) * 17;
            return 1;
        }
        if (n == 6) {
            *out = (uint32_t)hex;
            return 1;
        }
        if (n == 8 && (hex & 255) == 255) {
            *out = (uint32_t)(hex >> 8);
            return 1;
        }
        return 0;
    }
    static const struct {
        const char *name;
        uint32_t rgb;
    } colors[] = {{"black", 0},
                  {"white", 0xffffff},
                  {"red", 0xff0000},
                  {"green", 0x008000},
                  {"blue", 0x0000ff},
                  {"yellow", 0xffff00},
                  {"gray", 0x808080},
                  {"grey", 0x808080},
                  {"silver", 0xc0c0c0},
                  {"maroon", 0x800000},
                  {"purple", 0x800080},
                  {"fuchsia", 0xff00ff},
                  {"lime", 0x00ff00},
                  {"olive", 0x808000},
                  {"navy", 0x000080},
                  {"teal", 0x008080},
                  {"aqua", 0x00ffff},
                  {"orange", 0xffa500},
                  {"rebeccapurple", 0x663399}};
    for (unsigned i = 0; i < sizeof(colors) / sizeof(*colors); i++)
        if (!strcmp(v, colors[i].name)) {
            *out = colors[i].rgb;
            return 1;
        }
    if (!strncmp(v, "rgb(", 4) || !strncmp(v, "rgba(", 5)) {
        const char *p = strchr(v, '(') + 1;
        unsigned c[3];
        for (unsigned i = 0; i < 3; i++) {
            while (*p == ' ' || *p == ',')
                p++;
            char *end;
            long x = strtol(p, &end, 10);
            if (end == p)
                return 0;
            p = end;
            if (*p == '%') {
                x = x * 255 / 100;
                p++;
            }
            if (x < 0)
                x = 0;
            if (x > 255)
                x = 255;
            c[i] = (unsigned)x;
        }
        while (*p == ' ')
            p++;
        if (*p == ',' || *p == '/') {
            p++;
            while (*p == ' ')
                p++;
            if (strcmp(p, "1)") && strcmp(p, "100%)"))
                return 0;
        } else if (*p != ')')
            return 0;
        *out = (c[0] << 16) | (c[1] << 8) | c[2];
        return 1;
    }
    return 0;
}
/* Positive values are px; negative encodings retain relative units until layout. */
static int length(const char *v, int *out) {
    if (!strcmp(v, "auto")) {
        *out = -1;
        return 1;
    }
    char *end;
    long whole = strtol(v, &end, 10);
    if (*v == '-' || (end == v && !(v[0] == '.' && v[1] >= '0' && v[1] <= '9')) || whole < 0 ||
        whole > 4096)
        return 0;
    int fraction = 0;
    if (*end == '.') {
        end++;
        for (int place = 100; place && *end >= '0' && *end <= '9'; place /= 10)
            fraction += (*end++ - '0') * place;
        while (*end >= '0' && *end <= '9')
            end++;
    }
    if (!strcmp(end, "px") || (!*end && whole == 0)) {
        *out = (int)whole;
        return 1;
    }
    if (!strcmp(end, "%") && whole <= 1000) {
        *out = -10000 - (int)whole;
        return 1;
    }
    if (!strcmp(end, "em") && whole <= 100) {
        *out = -20000 - (int)whole * 1000 - fraction;
        return 1;
    }
    if (!strcmp(end, "rem") && whole <= 100) {
        *out = ((int)whole * 1000 + fraction) * 20 / 1000;
        return 1;
    }
    if (!strcmp(end, "pt")) {
        *out = (int)whole * 4 / 3;
        return 1;
    }
    return 0;
}
int browser_css_length(int value, int parent, int font) {
    if (value <= -20000)
        return (-value - 20000) * font / 1000;
    if (value <= -10000)
        return (-value - 10000) * parent / 100;
    return value;
}
#include "style_grid.inc"
static int value(int property, const char *v, int *out) {
    if (!strcmp(v, "inherit")) {
        *out = -2;
        return 1;
    }
    if (property == C_COLOR || property == C_BACKGROUND || property == C_BORDER_COLOR) {
        uint32_t c;
        if (!color(v, &c))
            return 0;
        *out = (int)c;
        return 1;
    }
    if (property == C_WEIGHT) {
        if (!strcmp(v, "bold") || !strcmp(v, "bolder")) {
            *out = 1;
            return 1;
        }
        if (!strcmp(v, "normal")) {
            *out = 0;
            return 1;
        }
        *out = atoi(v) >= 600;
        return *v >= '0' && *v <= '9';
    }
    if (property == C_ITALIC) {
        if (!strcmp(v, "italic") || !strcmp(v, "oblique")) {
            *out = 1;
            return 1;
        }
        if (!strcmp(v, "normal")) {
            *out = 0;
            return 1;
        }
        return 0;
    }
    if (property == C_DISPLAY) {
        if (!strcmp(v, "none"))
            *out = 0;
        else if (!strcmp(v, "inline"))
            *out = 1;
        else if (!strcmp(v, "block"))
            *out = 2;
        else if (!strcmp(v, "inline-block"))
            *out = 3;
        else if (!strcmp(v, "flex") || !strcmp(v, "inline-flex"))
            *out = 4;
        else if (!strcmp(v, "grid") || !strcmp(v, "inline-grid"))
            *out = 5;
        else
            return 0;
        return 1;
    }
    if (property >= C_GRID_COL_START && property <= C_GRID_ROW_END)
        return grid_line(v, out);
    if (property == C_GRID_FLOW) {
        if (!strcmp(v, "row"))
            *out = 0;
        else if (!strcmp(v, "dense") || !strcmp(v, "row dense"))
            *out = 1;
        else
            return 0;
        return 1;
    }
    if (property == C_JUSTIFY || property == C_ALIGN_CONTENT) {
        if (!strcmp(v, "normal") || !strcmp(v, "stretch"))
            *out = 6;
        else if (!strcmp(v, "flex-start") || !strcmp(v, "start"))
            *out = 0;
        else if (!strcmp(v, "center"))
            *out = 1;
        else if (!strcmp(v, "flex-end") || !strcmp(v, "end"))
            *out = 2;
        else if (!strcmp(v, "space-between"))
            *out = 3;
        else if (!strcmp(v, "space-around"))
            *out = 4;
        else if (!strcmp(v, "space-evenly"))
            *out = 5;
        else
            return 0;
        return 1;
    }
    if (property == C_BOX_SIZING) {
        if (!strcmp(v, "border-box"))
            *out = 1;
        else if (!strcmp(v, "content-box"))
            *out = 0;
        else
            return 0;
        return 1;
    }
    if (property == C_WRAP) {
        if (!strcmp(v, "nowrap"))
            *out = 0;
        else if (!strcmp(v, "wrap"))
            *out = 1;
        else
            return 0;
        return 1;
    }
    if (property == C_ALIGN_ITEMS || property == C_ALIGN_SELF || property == C_JUSTIFY_ITEMS ||
        property == C_JUSTIFY_SELF) {
        if (!strcmp(v, "stretch") || !strcmp(v, "normal"))
            *out = 0;
        else if (!strcmp(v, "center"))
            *out = 1;
        else if (!strcmp(v, "flex-end") || !strcmp(v, "end"))
            *out = 2;
        else if (!strcmp(v, "flex-start") || !strcmp(v, "start"))
            *out = 3;
        else if (!strcmp(v, "auto") && (property == C_ALIGN_SELF || property == C_JUSTIFY_SELF))
            *out = -1;
        else
            return 0;
        return 1;
    }
    if (property == C_ORDER) {
        char *end;
        long n = strtol(v, &end, 10);
        if (end == v || *end || n < -4096 || n > 4096)
            return 0;
        *out = (int)n;
        return 1;
    }
    if (property == C_GROW || property == C_SHRINK) {
        char *end;
        long n = strtol(v, &end, 10);
        if (*v == '-' || (end == v && !(v[0] == '.' && v[1] >= '0' && v[1] <= '9')) || n < 0 ||
            n > 1000)
            return 0;
        int fraction = 0;
        if (*end == '.') {
            end++;
            for (int place = 100; place && *end >= '0' && *end <= '9'; place /= 10)
                fraction += (*end++ - '0') * place;
            while (*end >= '0' && *end <= '9')
                end++;
        }
        if (*end)
            return 0;
        *out = (int)n * 1000 + fraction;
        return 1;
    }
    if (property == C_FLEX_DIRECTION) {
        if (!strcmp(v, "row"))
            *out = 0;
        else if (!strcmp(v, "column"))
            *out = 1;
        else if (!strcmp(v, "row-reverse"))
            *out = 2;
        else if (!strcmp(v, "column-reverse"))
            *out = 3;
        else
            return 0;
        return 1;
    }
    if (property == C_SPACE) {
        if (!strcmp(v, "pre") || !strcmp(v, "pre-wrap"))
            *out = 1;
        else if (!strcmp(v, "normal"))
            *out = 0;
        else
            return 0;
        return 1;
    }
    if (property == C_DECORATION) {
        *out = strstr(v, "underline") != NULL;
        return 1;
    }
    if (property == C_ALIGN) {
        if (!strcmp(v, "center"))
            *out = 1;
        else if (!strcmp(v, "right"))
            *out = 2;
        else if (!strcmp(v, "left") || !strcmp(v, "start"))
            *out = 0;
        else
            return 0;
        return 1;
    }
    if (property == C_LINE && !strcmp(v, "normal")) {
        *out = 0;
        return 1;
    }
    if (property == C_LINE && strspn(v, "0123456789.") == strlen(v) && strlen(v) < 20) {
        char em[24];
        snprintf(em, sizeof(em), "%sem", v);
        return length(em, out);
    }
    if (property == C_SIZE) {
        if (!strcmp(v, "small")) {
            *out = 16;
            return 1;
        }
        if (!strcmp(v, "medium")) {
            *out = 20;
            return 1;
        }
        if (!strcmp(v, "large")) {
            *out = 24;
            return 1;
        }
    }
    return length(v, out);
}
static void put(BrowserStyle *s, int p, const char *v, uint64_t rank) {
    if (p >= C_GRID_COLUMNS && p <= C_GRID_AUTO_COLUMNS) {
        BrowserTracks tracks = {0};
        if (grid_tracks(v, &tracks, 0) && (p <= C_GRID_ROWS || tracks.count) &&
            (p == C_GRID_COLUMNS || !tracks.auto_repeat) && rank >= s->priority[p]) {
            s->grid[p - C_GRID_COLUMNS] = tracks;
            s->priority[p] = rank;
            s->mask |= 1ull << p;
            s->value[p] = (int)tracks.count;
        }
        return;
    }
    int parsed;
    if (value(p, v, &parsed) && rank >= s->priority[p]) {
        s->priority[p] = rank;
        s->value[p] = parsed;
        s->mask |= 1ull << p;
    }
}
static void sides(BrowserStyle *s, int start, const char *v, uint64_t rank) {
    char tokens[4][64];
    unsigned n = 0;
    while (*v && n < 4) {
        while (*v == ' ')
            v++;
        if (!*v)
            break;
        unsigned k = 0;
        while (*v && *v != ' ') {
            if (k == 63)
                return;
            tokens[n][k++] = *v++;
        }
        tokens[n++][k] = 0;
    }
    if (!n || *v)
        return;
    put(s, start, tokens[0], rank);
    put(s, start + 1, tokens[n > 1 ? 1 : 0], rank);
    put(s, start + 2, tokens[n > 2 ? 2 : 0], rank);
    put(s, start + 3, tokens[n > 3 ? 3 : n > 1 ? 1 : 0], rank);
}
static void border(BrowserStyle *s, const char *v, uint64_t rank) {
    char tokens[3][64] = {{0}};
    char width_text[64] = {0}, color_text[64] = {0};
    unsigned count = 0;
    while (*v && count < 3) {
        while (*v == ' ')
            v++;
        if (!*v)
            break;
        unsigned length = 0;
        while (*v && *v != ' ') {
            if (length == sizeof(tokens[count]) - 1)
                return;
            tokens[count][length++] = *v++;
        }
        count++;
    }
    while (*v == ' ')
        v++;
    if (!count || *v)
        return;
    int width = -1;
    uint32_t color_value = 0;
    int has_color = 0, has_style = 0;
    for (unsigned i = 0; i < count; i++) {
        if (!strcmp(tokens[i], "solid")) {
            has_style = 1;
            continue;
        }
        if (!strcmp(tokens[i], "none")) {
            width = 0;
            has_style = 1;
            continue;
        }
        if (width < 0 && length(tokens[i], &width)) {
            strcpy(width_text, tokens[i]);
            continue;
        }
        if (!has_color && color(tokens[i], &color_value)) {
            has_color = 1;
            strcpy(color_text, tokens[i]);
            continue;
        }
        return;
    }
    if (!has_style && count > 1)
        return;
    if (has_color && width < 0) {
        width = 3;
        strcpy(width_text, "3px");
    }
    if (width >= 0 && *width_text)
        put(s, C_BORDER, width_text, rank);
    if (has_color)
        put(s, C_BORDER_COLOR, color_text, rank);
    if (has_style && !strcmp(tokens[count - 1], "none"))
        put(s, C_BORDER, "0", rank);
}
static void apply_value(BrowserStyle *s, const char *name, const char *v, uint64_t rank) {
    if (!strcmp(name, "place-items") || !strcmp(name, "place-self")) {
        char a[64], b[64];
        const char *space = strchr(v, ' ');
        size_t n = space ? (size_t)(space - v) : strlen(v);
        if (n >= sizeof(a))
            return;
        memcpy(a, v, n);
        a[n] = 0;
        if (space) {
            if (strlen(space + 1) >= sizeof(b))
                return;
            strcpy(b, space + 1);
            grid_trim(b);
        } else
            strcpy(b, a);
        int first = !strcmp(name, "place-items") ? C_ALIGN_ITEMS : C_ALIGN_SELF,
            second = first == C_ALIGN_ITEMS ? C_JUSTIFY_ITEMS : C_JUSTIFY_SELF;
        int ignored;
        if (!value(first, a, &ignored) || !value(second, b, &ignored))
            return;
        put(s, first, a, rank);
        put(s, second, b, rank);
        return;
    }
    if (!strcmp(name, "grid-gap"))
        name = "gap";
    if (!strcmp(name, "grid-row-gap"))
        name = "row-gap";
    if (!strcmp(name, "grid-column-gap"))
        name = "column-gap";
    if (!strcmp(name, "grid-column") || !strcmp(name, "grid-row")) {
        int start = !strcmp(name, "grid-column") ? C_GRID_COL_START : C_GRID_ROW_START;
        char a[128], b[128];
        const char *slash = strchr(v, '/');
        size_t n = slash ? (size_t)(slash - v) : strlen(v);
        if (n >= sizeof(a))
            return;
        memcpy(a, v, n);
        a[n] = 0;
        grid_trim(a);
        if (slash) {
            if (strlen(slash + 1) >= sizeof(b))
                return;
            strcpy(b, slash + 1);
            grid_trim(b);
        } else
            strcpy(b, "auto");
        int ignored;
        if (!grid_line(a, &ignored) || !grid_line(b, &ignored))
            return;
        put(s, start, a, rank);
        put(s, start + 1, b, rank);
        return;
    }
    if (!strcmp(name, "background")) {
        put(s, C_BACKGROUND, v, rank);
        return;
    }
    if (!strcmp(name, "text-decoration")) {
        put(s, C_DECORATION, v, rank);
        return;
    }
    if (!strcmp(name, "border")) {
        border(s, v, rank);
        return;
    }
    if (!strcmp(name, "margin")) {
        sides(s, C_MT, v, rank);
        return;
    }
    if (!strcmp(name, "padding")) {
        sides(s, C_PT, v, rank);
        return;
    }
    if (!strcmp(name, "gap")) {
        char row[64], column[64];
        const char *space = strchr(v, ' ');
        if (!space) {
            put(s, C_ROW_GAP, v, rank);
            put(s, C_GAP, v, rank);
            return;
        }
        size_t n = (size_t)(space - v);
        if (n >= sizeof(row) || strlen(space + 1) >= sizeof(column))
            return;
        memcpy(row, v, n);
        row[n] = 0;
        strcpy(column, space + 1);
        put(s, C_ROW_GAP, row, rank);
        put(s, C_GAP, column, rank);
        return;
    }
    if (!strcmp(name, "flex")) {
        if (!strcmp(v, "none")) {
            put(s, C_GROW, "0", rank);
            put(s, C_SHRINK, "0", rank);
            put(s, C_BASIS, "auto", rank);
            return;
        }
        if (!strcmp(v, "auto")) {
            put(s, C_GROW, "1", rank);
            put(s, C_SHRINK, "1", rank);
            put(s, C_BASIS, "auto", rank);
            return;
        }
        char copy[256];
        if (strlen(v) >= sizeof(copy))
            return;
        strcpy(copy, v);
        char *tokens[3];
        unsigned count = 0;
        char *p = copy;
        while (*p && count < 3) {
            while (*p == ' ')
                p++;
            if (!*p)
                break;
            tokens[count++] = p;
            while (*p && *p != ' ')
                p++;
            if (*p)
                *p++ = 0;
        }
        if (*p || !count)
            return;
        int n;
        if (!value(C_GROW, tokens[0], &n)) {
            if (count == 1) {
                put(s, C_GROW, "1", rank);
                put(s, C_SHRINK, "1", rank);
                put(s, C_BASIS, tokens[0], rank);
            }
            return;
        }
        if (count > 1 && !value(C_SHRINK, tokens[1], &n)) {
            if (count != 2)
                return;
            put(s, C_BASIS, tokens[1], rank);
            put(s, C_SHRINK, "1", rank);
        } else {
            put(s, C_SHRINK, count > 1 ? tokens[1] : "1", rank);
            put(s, C_BASIS, count > 2 ? tokens[2] : "0%", rank);
        }
        put(s, C_GROW, tokens[0], rank);
        return;
    }
    for (int p = 0; p < C_COUNT; p++)
        if (!strcmp(name, names[p])) {
            put(s, p, v, rank);
            return;
        }
}
#include "style_values.inc"
static void declarations(Cascade *cascade, BrowserStyle *s, lxb_css_rule_declaration_list_t *list,
                         uint64_t rank) {
    if (!list)
        return;
    unsigned order = 0;
    for (lxb_css_rule_t *r = list->first; r && order < 256; r = r->next, order++) {
        if (r->type != LXB_CSS_RULE_DECLARATION)
            continue;
        lxb_css_rule_declaration_t *decl = lxb_css_rule_declaration(r);
        Output name = {0}, v = {0};
        if (lxb_css_rule_declaration_serialize_name(decl, collect, &name) != LXB_STATUS_OK ||
            lxb_css_property_serialize(decl->u.user, decl->type, collect, &v) != LXB_STATUS_OK)
            continue;
        uint64_t priority = rank + order + (decl->important ? (1ull << 63) : 0);
        if (s)
            cascade_value(cascade, s, name.text, v.text, priority);
    }
}
BrowserStyle *browser_css_style(BrowserDocument *d, lxb_dom_node_t *node) {
    /* Only the current build assigns user pointers; detached nodes are not dereferenced. */
    (void)d;
    return node ? (BrowserStyle *)node->user : NULL;
}
typedef struct {
    Cascade *cascade;
    lxb_css_rule_declaration_list_t *list;
    uint64_t order;
} Match;
static lxb_status_t match(lxb_dom_node_t *node, lxb_css_selector_specificity_t spec, void *ctx) {
    Match *m = ctx;
    BrowserStyle *s = browser_css_style(m->cascade->doc, node);
    if (s)
        declarations(m->cascade, s, m->list, ((uint64_t)spec << 24) + m->order);
    return LXB_STATUS_OK;
}
static void rules(Cascade *cascade, lxb_selectors_t *select, lxb_css_rule_list_t *list,
                  const uint8_t *css, size_t length, unsigned *order, unsigned depth) {
    if (!list || depth > 16)
        return;
    BrowserDocument *d = cascade->doc;
    for (lxb_css_rule_t *r = list->first; r; r = r->next) {
        if (++*order > 256) {
            snprintf(d->warning, sizeof(d->warning), "CSS rule limit reached.");
            break;
        }
        if (r->type == LXB_CSS_RULE_AT_RULE) {
            lxb_css_rule_at_t *at = lxb_css_rule_at(r);
            if (at->type == LXB_CSS_AT_RULE_MEDIA && at->u.media &&
                at->prelude_begin <= at->prelude_end && at->prelude_end <= length &&
                media_matches(css + at->prelude_begin, at->prelude_end - at->prelude_begin,
                              d->width))
                rules(cascade, select, at->u.media->block, css, length, order, depth + 1);
        } else if (r->type == LXB_CSS_RULE_STYLE) {
            lxb_css_rule_style_t *style = lxb_css_rule_style(r);
            Match m = {cascade, style->declarations, (uint64_t)*order * 256};
            lxb_selectors_find(select, lxb_dom_interface_node(d->dom), style->selector, match, &m);
        }
    }
}
static void sheet(Cascade *cascade, const uint8_t *css, size_t length, unsigned *order,
                  lxb_dom_node_t *inline_node) {
    BrowserDocument *d = cascade->doc;
    if (length > 65536)
        return;
    lxb_css_parser_t *p = lxb_css_parser_create();
    lxb_css_stylesheet_t *ss = NULL;
    lxb_selectors_t *select = NULL;
    if (!p || lxb_css_parser_init(p, NULL) != LXB_STATUS_OK)
        goto done;
    ss = lxb_css_stylesheet_create(NULL);
    if (!ss)
        goto done;
    if (inline_node) {
        p->memory = ss->memory;
        lxb_css_rule_declaration_list_t *list = lxb_css_declaration_list_parse(p, css, length);
        if (list)
            declarations(cascade, browser_css_style(d, inline_node), list, 1ull << 62);
        goto done;
    }
    if (lxb_css_stylesheet_parse(ss, p, css, length) != LXB_STATUS_OK || !ss->root)
        goto done;
    select = lxb_selectors_create();
    if (!select || lxb_selectors_init(select) != LXB_STATUS_OK)
        goto done;
    rules(cascade, select, lxb_css_rule_list(ss->root), css, length, order, 0);
done:
    if (select)
        lxb_selectors_destroy(select, true);
    if (p)
        lxb_css_parser_destroy(p, true);
    if (ss)
        lxb_css_stylesheet_destroy(ss, true);
}
int browser_css_build(BrowserDocument *d) {
    if (!d->dom)
        return 0;
    if (!d->styles)
        d->styles = kcalloc(BROWSER_NODES, sizeof(*d->styles));
    if (!d->styles)
        return -1;
    memset(d->styles, 0, BROWSER_NODES * sizeof(*d->styles));
    d->style_count = 0;
    lxb_dom_node_t *root = lxb_dom_interface_node(d->dom);
    unsigned visits = 0;
    for (lxb_dom_node_t *n = root; n && visits++ < 65536; n = browser_next_node(n, root)) {
        n->user = NULL;
        if (n->type == LXB_DOM_NODE_TYPE_ELEMENT && d->style_count < BROWSER_NODES) {
            BrowserStyle *s = &d->styles[d->style_count++];
            s->node = n;
            n->user = s;
        }
    }
    Cascade *cascade = kcalloc(1, sizeof(*cascade));
    if (!cascade)
        return -1;
    cascade->doc = d;
    unsigned order = 0;
    for (unsigned i = 0; i < d->style_count; i++) {
        lxb_dom_node_t *n = d->styles[i].node;
        if (n->local_name == LXB_TAG_STYLE) {
            size_t len;
            uint8_t *text = lxb_dom_node_text_content(n, &len);
            if (text) {
                sheet(cascade, text, len, &order, NULL);
                lxb_dom_document_destroy_text(n->owner_document, text);
            }
        }
        for (unsigned j = 0; j < d->resource_count; j++)
            if (d->resources[j].node == n && d->resources[j].kind == BROWSER_RESOURCE_CSS)
                sheet(cascade, d->resources[j].data, d->resources[j].length, &order, NULL);
    }
    for (unsigned i = 0; i < d->style_count; i++) {
        size_t len;
        const uint8_t *v = browser_attribute(d->styles[i].node, "style", &len);
        if (v)
            sheet(cascade, v, len, &order, d->styles[i].node);
    }
    resolve_pending(cascade);
    kfree(cascade);
    return 0;
}
