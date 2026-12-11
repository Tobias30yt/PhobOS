#include "browser_document.h"
#include "console.h"
#include "memory.h"
#include <string.h>

static int fixed_width(uint32_t c) {
    (void)c;
    return 10;
}
static int failure(unsigned line) {
    console_write("BROWSER_TEST_FAIL css line ");
    console_write_uint(line);
    console_putchar('\n');
    return -1;
}
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            browser_document_destroy(d);                                                           \
            return failure(__LINE__);                                                              \
        }                                                                                          \
    } while (0)
static const BrowserBox *box(BrowserDocument *d, uint32_t color) {
    unsigned n;
    const BrowserBox *b = browser_document_boxes(d, &n);
    for (unsigned i = 0; i < n; i++)
        if (b[i].background == color)
            return b + i;
    return NULL;
}
int browser_css_compat_tests(void) {
    const char html[] =
        "<style>"
        ".row{display:flex;width:300px;gap:10px}.row>div{height:20px;min-width:0}"
        "#growA{flex:1;background:#110001}#growB{flex:2;background:#110002}"
        "#shrink>div{width:200px}#shrinkA{background:#110003}#shrinkB{background:#110004}"
        "#limitA{flex:1;max-width:60px;background:#110005}#limitB{flex:1;background:#110006}"
        "#wrap{width:210px;flex-wrap:wrap;gap:7px 10px}#wrap>div{flex:0 0 100px}"
        "#wrapA{background:#110007}#wrapB{background:#110008}#wrapC{background:#110009}"
        "#reverse{flex-direction:row-reverse}#reverse>div{width:50px}"
        "#revA{background:#11000a}#revB{order:-1;background:#11000b}"
        "#align{height:80px;align-items:center}#align>div{width:50px}"
        "#alignA{background:#11000c}#alignB{align-self:flex-end;background:#11000d}"
        "#column{width:100px;height:100px;flex-direction:column;justify-content:space-between;"
        "align-items:center}"
        "#column>div{width:40px}#colA{background:#11000e}#colB{background:#11000f}"
        "#sizing{box-sizing:border-box;width:100px;height:60px;padding:10px;border:2px solid "
        "red;background:#110010;margin:auto}"
        "#minimum{width:10px;min-width:70px;min-height:40px;background:#110011}"
        "#nested{width:200px}#nested>div{flex:1;height:auto}"
        "#nestedA{display:flex;gap:10px}#nestedA>div{flex:1;height:30px;background:#110012}"
        "#nestedB{background:#110013}"
        "#variables{--tone:#13579b;--size:90px;--derived:var(--tone)}"
        "#variable{color:var(--missing,var(--derived));width:var(--size);background:#110014}"
        "#inherit{--tone:red;color:var(--derived)}"
        "#cycle{--a:var(--b);--b:var(--a);color:var(--a,#2468ac)}"
        "#invalid{width:50px;width:var(--missing);background:#110015}"
        "#responsive{width:150px;background:#110016}"
        "#boundsA{flex:1;max-width:60px;background:#110017}#boundsB{flex:1;min-width:200px;"
        "background:#110018}"
        "#partialA{flex:0.25 1 0;background:#110019}#partialB{flex:0.25 1 0;background:#11001a}"
        "#percent{width:50%;max-width:50%;padding:5%;box-sizing:border-box;background:#11001b}"
        "#fallbackCycle{--a:var(--b,var(--a));--b:red;color:var(--a,#3579bd)}"
        "#unset{--tone:initial;color:var(--tone,#468ace)}"
        "#precedence{--x:red!important;--x:blue;color:var(--x)}"
        "#columnReverse{height:100px;flex-direction:column-reverse;background:#11001c}"
        "#columnReverse>div{width:50px}#columnRevA{background:#11001d}#columnRevB{background:#"
        "11001e}"
        "@media screen and (max-width:400px){#responsive{width:75px}#variables{--size:60px}}"
        "@media (min-width:500px){@media screen{#responsive{width:180px}}}"
        "@media print{#responsive{width:999px}}"
        "@media (unknown-feature:1px){#responsive{width:999px}}"
        "</style>"
        "<div class=row><div id=growA></div><div id=growB></div></div>"
        "<div class=row id=shrink><div id=shrinkA></div><div id=shrinkB></div></div>"
        "<div class=row><div id=limitA></div><div id=limitB></div></div>"
        "<div class=row id=wrap><div id=wrapA></div><div id=wrapB></div><div id=wrapC></div></div>"
        "<div class=row id=reverse><div id=revA></div><div id=revB></div></div>"
        "<div class=row id=align><div id=alignA></div><div id=alignB></div></div>"
        "<div class=row id=column><div id=colA></div><div id=colB></div></div>"
        "<div id=sizing></div><div id=minimum></div>"
        "<div class=row id=nested><div id=nestedA><div></div><div></div></div><div "
        "id=nestedB></div></div>"
        "<section id=variables><div id=variable>V</div><div id=inherit>I</div><div "
        "id=cycle>C</div></section>"
        "<div id=invalid></div><div id=responsive></div>"
        "<div class=row><div id=boundsA></div><div id=boundsB></div></div>"
        "<div class=row><div id=partialA></div><div id=partialB></div></div>"
        "<div class=row><div id=percent></div></div>"
        "<div id=fallbackCycle>F</div><div id=unset>U</div><div id=precedence>P</div>"
        "<div class=row id=columnReverse><div id=columnRevA></div><div id=columnRevB></div></div>";
    size_t parser_before = ph_browser_parser_memory(), heap_before = memory_get_used();
    BrowserDocument *d =
        browser_document_parse((const uint8_t *)html, strlen(html), "http://test.invalid/", 0);
    CHECK(d);
    for (unsigned repeat = 0; repeat < 6; repeat++) {
        int width = repeat & 1 ? 300 : 600;
        browser_document_layout(d, width, fixed_width);
        for (unsigned color = 0x110001; color <= 0x11001e; color++)
            CHECK(box(d, color));
        CHECK(box(d, 0x110001)->width == 96 && box(d, 0x110002)->width == 194);
        CHECK(box(d, 0x110003)->width == 145 && box(d, 0x110004)->width == 145);
        CHECK(box(d, 0x110005)->width == 60 && box(d, 0x110006)->width == 230);
        CHECK(box(d, 0x110008)->x - box(d, 0x110007)->x == 110);
        CHECK(box(d, 0x110008)->y == box(d, 0x110007)->y);
        CHECK(box(d, 0x110009)->y - box(d, 0x110007)->y == 27);
        CHECK(box(d, 0x11000b)->x == 250 && box(d, 0x11000a)->x == 190);
        CHECK(box(d, 0x11000d)->y - box(d, 0x11000c)->y == 30);
        CHECK(box(d, 0x11000e)->x == 30 && box(d, 0x11000f)->y - box(d, 0x11000e)->y == 80);
        CHECK(box(d, 0x110010)->width == 100 && box(d, 0x110010)->height == 60 &&
              box(d, 0x110010)->x == (width - 100) / 2);
        CHECK(box(d, 0x110011)->width == 70 && box(d, 0x110011)->height == 40);
        CHECK(box(d, 0x110012)->width == 42 && box(d, 0x110013)->width == 95 &&
              box(d, 0x110013)->height == 30);
        CHECK(box(d, 0x110014)->width == (width == 600 ? 90 : 60));
        CHECK(box(d, 0x110015)->width == width);
        CHECK(box(d, 0x110016)->width == (width == 600 ? 180 : 75));
        CHECK(box(d, 0x110017)->width == 60 && box(d, 0x110018)->width == 230);
        CHECK(box(d, 0x110019)->width == 72 && box(d, 0x11001a)->width == 73);
        CHECK(box(d, 0x11001b)->width == 150);
        CHECK(box(d, 0x11001d)->y - box(d, 0x11001c)->y == 80);
        CHECK(box(d, 0x11001e)->y - box(d, 0x11001c)->y == 50);
        unsigned count;
        const BrowserGlyph *g = browser_document_glyphs(d, &count);
        int v = 0, i = 0, c = 0, f = 0, u = 0, p = 0;
        for (unsigned k = 0; k < count; k++) {
            if (g[k].codepoint == 'F')
                f = g[k].color == 0x3579bd;
            if (g[k].codepoint == 'U')
                u = g[k].color == 0x468ace;
            if (g[k].codepoint == 'P')
                p = g[k].color == 0xff0000;
            if (g[k].codepoint == 'V')
                v = g[k].color == 0x13579b;
            if (g[k].codepoint == 'I')
                i = g[k].color == 0x13579b;
            if (g[k].codepoint == 'C')
                c = g[k].color == 0x2468ac;
        }
        CHECK(v && i && c && f && u && p);
        CHECK(!browser_document_truncated(d));
    }
    browser_document_destroy(d);
    d = NULL;
    CHECK(ph_browser_parser_memory() == parser_before && memory_get_used() == heap_before);
    console_writeln("BROWSER_CSS_COMPAT_PASS");
    return 0;
}
