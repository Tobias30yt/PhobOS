#ifndef PH_BROWSER_INTERNAL_H
#define PH_BROWSER_INTERNAL_H
#include "browser_document.h"
#include "lexbor/dom/interfaces/character_data.h"
#include "lexbor/html/html.h"
#define BROWSER_NODES 2048
#define BROWSER_RESOURCES 24
#define BROWSER_BOXES 2048
#define CSS_THEME 0xff000000u
#define CSS_CLEAR 0xfe000000u
enum {
    C_COLOR,
    C_BACKGROUND,
    C_SIZE,
    C_WEIGHT,
    C_DISPLAY,
    C_SPACE,
    C_MT,
    C_MR,
    C_MB,
    C_ML,
    C_PT,
    C_PR,
    C_PB,
    C_PL,
    C_WIDTH,
    C_HEIGHT,
    C_LINE,
    C_DECORATION,
    C_ALIGN,
    C_BORDER,
    C_BORDER_COLOR,
    C_BORDER_RADIUS,
    C_ITALIC,
    C_MAX_WIDTH,
    C_MAX_HEIGHT,
    C_JUSTIFY,
    C_FLEX_DIRECTION,
    C_GAP,
    C_BOX_SIZING,
    C_MIN_WIDTH,
    C_MIN_HEIGHT,
    C_GROW,
    C_SHRINK,
    C_BASIS,
    C_WRAP,
    C_ALIGN_ITEMS,
    C_ALIGN_SELF,
    C_ORDER,
    C_ROW_GAP,
    C_GRID_COLUMNS,
    C_GRID_ROWS,
    C_GRID_AUTO_ROWS,
    C_GRID_AUTO_COLUMNS,
    C_GRID_COL_START,
    C_GRID_COL_END,
    C_GRID_ROW_START,
    C_GRID_ROW_END,
    C_JUSTIFY_ITEMS,
    C_JUSTIFY_SELF,
    C_ALIGN_CONTENT,
    C_GRID_FLOW,
    C_COUNT
};
enum { BROWSER_RESOURCE_CSS, BROWSER_RESOURCE_SCRIPT, BROWSER_RESOURCE_IMAGE };
#define BROWSER_GRID_TRACKS 16
#define CSS_FR 1000000
#define CSS_GRID_SPAN 2000
typedef struct {
    int min, max;
} BrowserTrack;
typedef struct {
    BrowserTrack track[BROWSER_GRID_TRACKS];
    unsigned count;
    int auto_repeat;
} BrowserTracks;
typedef struct {
    lxb_dom_node_t *node;
    BrowserTracks grid[4];
    uint64_t priority[C_COUNT];
    int value[C_COUNT];
    uint64_t mask;
} BrowserStyle;
typedef struct {
    uint32_t color;
    int size, bold, pre, underline, italic, align, line;
} BrowserPaint;
typedef struct BrowserScript BrowserScript;
typedef struct {
    lxb_dom_node_t *node;
    int x, width, line, height, align, auto_height, root_box;
    int minimum, maximum, basis, grow, shrink, outer;
    int column, col_span, row_span, area_width;
    unsigned glyph_begin, glyph_end, box_begin, box_end, image_begin, image_end, anchor_begin,
        anchor_end;
} BrowserLayoutItem;
typedef struct {
    BrowserLayoutItem items[64];
    unsigned count, lines;
    int left, right, start_y, line_height, gap, row_gap, direction, justify, height;
    int grid, row_align, font, definite_height;
    BrowserTrack rows[64];
} BrowserLayout;
struct BrowserDocument {
    lxb_html_document_t *dom;
    uint8_t *plain;
    size_t plain_length;
    char title[256], base[BROWSER_URL], origin[BROWSER_URL];
    char links[BROWSER_LINKS][BROWSER_URL];
    struct {
        char name[128];
        int y;
    } anchors[128];
    BrowserGlyph glyphs[BROWSER_GLYPHS];
    BrowserBox boxes[BROWSER_BOXES];
    BrowserStyle *styles;
    unsigned style_count, box_count;
    lxb_dom_node_t *actions[BROWSER_NODES];
    unsigned action_count;
    struct {
        lxb_dom_node_t *node;
        uint8_t *data;
        size_t length;
        uint32_t *pixels;
        uint32_t width, height;
        int kind;
    } resources[BROWSER_RESOURCES];
    unsigned resource_count;
    BrowserImage images[BROWSER_RESOURCES];
    unsigned image_count;
    size_t image_pixels;
    BrowserScript *script;
    char warning[160];
    unsigned count, link_count, anchor_count;
    int height, truncated, width, x, y, space, left, right, line_height, line_start, dirty;
    BrowserPaint paint;
    unsigned action;
    int (*measure)(uint32_t);
};
lxb_dom_node_t *browser_next_node(lxb_dom_node_t *, lxb_dom_node_t *root);
const lxb_char_t *browser_attribute(lxb_dom_node_t *, const char *, size_t *);
int browser_css_build(BrowserDocument *);
BrowserStyle *browser_css_style(BrowserDocument *, lxb_dom_node_t *);
int browser_css_length(int value, int parent, int font);
void browser_script_start(BrowserDocument *);
void browser_script_destroy(BrowserDocument *);
int browser_script_click(BrowserDocument *, lxb_dom_node_t *);
int browser_script_tick(BrowserDocument *);
int browser_script_eval(BrowserDocument *, const char *, size_t);
void browser_document_refresh_title(BrowserDocument *);
uint32_t browser_utf8_decode(const uint8_t **, const uint8_t *);
BrowserLayout *browser_layout_children(BrowserDocument *, lxb_dom_node_t *, BrowserPaint);
int browser_intrinsic_width(BrowserDocument *, lxb_dom_node_t *, int, int);
void browser_layout_spacing(int, int, unsigned, int *, int *);
void browser_layout_move(BrowserDocument *, BrowserLayoutItem *, int);
BrowserLayout *browser_grid_plan(BrowserDocument *, lxb_dom_node_t *, BrowserPaint);
int browser_grid_finish(BrowserDocument *, BrowserLayout *);
BrowserLayout *browser_flex_plan(BrowserDocument *, lxb_dom_node_t *, BrowserPaint);
int browser_flex_finish(BrowserDocument *, BrowserLayout *);
#endif
