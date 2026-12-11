#include "browser_document.h"
#include "console.h"
#include "memory.h"
#include <string.h>

static int fixed_width(uint32_t c) {
    (void)c;
    return 10;
}
static int failure(unsigned line) {
    console_write("BROWSER_TEST_FAIL grid line ");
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
static const BrowserBox *box(BrowserDocument *d, unsigned color) {
    unsigned count;
    const BrowserBox *boxes = browser_document_boxes(d, &count);
    for (unsigned i = 0; i < count; i++)
        if (boxes[i].background == color)
            return boxes + i;
    return NULL;
}
int browser_grid_tests(void) {
    const char html[] =
        "<style>.grid{display:grid;width:300px;gap:10px}.grid>div{min-width:0}"
        "#fraction{grid-template-columns:80px 1fr 2fr}#fraction>div{height:20px}"
        "#a{background:#210001}#b{background:#210002}#c{background:#210003}"
        "#repeat{width:320px;grid-template-columns:repeat(3,minmax(0,1fr));grid-auto-rows:40px;gap:"
        "6px 10px}"
        "#ra{background:#210004}#rb{background:#210005}#rc{background:#210006}#rd{background:#"
        "210007}"
        "#explicit{width:320px;grid-template-columns:repeat(3,100px);grid-template-rows:40px 50px}"
        "#wide{grid-column:2 / -1;grid-row:1 / span 2;background:#210008}"
        "#autoA{background:#210009}#autoB{background:#21000a}"
        "#dense,#sparse{width:320px;grid-template-columns:repeat(3,100px);grid-auto-rows:30px}#"
        "dense{grid-auto-flow:row dense}"
        ".span{grid-column:span 2}#denseLast{background:#21000b}#sparseLast{background:#21000c}"
        "#dense{background:#21000d}#sparse{background:#21000e}"
        "#minmax{width:210px;grid-template-columns:minmax(150px,1fr) "
        "1fr}#minA{background:#21000f}#minB{background:#210010}"
        "#align{height:100px;grid-template-columns:40px "
        "40px;grid-template-rows:40px;justify-content:center;align-content:center;justify-items:"
        "center;align-items:end}"
        "#align>div{width:20px;height:20px}#align{background:#210011}#aligned{background:#210012}"
        "#responsive{--columns:repeat(2,minmax(0,1fr));grid-template-columns:var(--columns);width:"
        "100%;grid-auto-rows:30px}"
        "#responseA{background:#210013}#responseB{background:#210014}"
        "@media screen and\n(max-width:400px){#responsive{--columns:1fr}}"
        "#rows{height:130px;grid-template-columns:1fr;grid-template-rows:1fr "
        "2fr}#rowA{background:#210015}#rowB{background:#210016}"
        "#nested{grid-template-columns:1fr "
        "1fr}#inside{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:5px}#inside>"
        "div{height:30px}"
        "#insideA{background:#210017}#insideB{background:#210018}#outside{background:#210019}"
        "#invalid{grid-template-columns:100px "
        "100px;grid-template-columns:repeat(999,1fr)}#invalidA{background:#21001a}"
        "#fit,#fill{width:320px;grid-template-columns:repeat(auto-fit,minmax(100px,1fr));grid-auto-"
        "rows:30px}"
        "#fill{grid-template-columns:repeat(auto-fill,minmax(100px,1fr))}#fitA{background:#21001b}#"
        "fitB{background:#21001c}#fillA{background:#21001d}"
        "#empty{grid-template-rows:40px 50px;background:#21001e}"
        "#zero{grid-template-columns:0fr 1fr}#zeroA{background:#21001f}#zeroB{background:#210020}"
        "#place{grid-template-columns:100px;grid-template-rows:60px;place-items:center}#placed{"
        "width:20px;height:20px;background:#210021}#place{background:#210022}"
        "#boundedRows{grid-template-rows:minmax(10px,40px);background:#210023}"
        "#intrinsic{grid-template-columns:min-content "
        "max-content}#intrinsicA{background:#210024}#intrinsicB{background:#210025}"
        "#start{grid-template-columns:auto "
        "auto;justify-content:start}#startA{background:#210026}#startB{background:#210027}"
        "</style>"
        "<div class=grid id=fraction><div id=a></div><div id=b></div><div id=c></div></div>"
        "<div class=grid id=repeat><div id=ra></div><div id=rb></div><div id=rc></div><div "
        "id=rd></div></div>"
        "<div class=grid id=explicit><div id=autoA></div><div id=wide></div><div "
        "id=autoB></div></div>"
        "<div class=grid id=dense><div class=span></div><div class=span></div><div "
        "id=denseLast></div></div>"
        "<div class=grid id=sparse><div class=span></div><div class=span></div><div "
        "id=sparseLast></div></div>"
        "<div class=grid id=minmax><div id=minA></div><div id=minB></div></div>"
        "<div class=grid id=align><div id=aligned></div></div>"
        "<div class=grid id=responsive><div id=responseA></div><div id=responseB></div></div>"
        "<div class=grid id=rows><div id=rowA></div><div id=rowB></div></div>"
        "<div class=grid id=nested><div id=inside><div id=insideA></div><div "
        "id=insideB></div></div><div id=outside></div></div>"
        "<div class=grid id=invalid><div id=invalidA></div></div>"
        "<div class=grid id=fit><div id=fitA></div><div id=fitB></div></div>"
        "<div class=grid id=fill><div id=fillA></div></div><div class=grid id=empty></div>"
        "<div class=grid id=zero><div id=zeroA></div><div id=zeroB></div></div>"
        "<div class=grid id=place><div id=placed></div></div><div class=grid id=boundedRows></div>"
        "<div class=grid id=intrinsic><div id=intrinsicA>aa bbb</div><div id=intrinsicB>aa "
        "bbb</div></div>"
        "<div class=grid id=start><div id=startA>AA</div><div id=startB>BBBB</div></div>";
    size_t parser_before = ph_browser_parser_memory(), heap_before = memory_get_used();
    BrowserDocument *d =
        browser_document_parse((const uint8_t *)html, strlen(html), "http://test.invalid/", 0);
    CHECK(d);
    for (unsigned iteration = 0; iteration < 4; iteration++) {
        int width = iteration & 1 ? 300 : 600;
        browser_document_layout(d, width, fixed_width);
        for (unsigned color = 0x210001; color <= 0x210027; color++)
            CHECK(box(d, color));
        CHECK(box(d, 0x210001)->width == 80 && box(d, 0x210002)->width == 66 &&
              box(d, 0x210003)->width == 134);
        CHECK(box(d, 0x210002)->x == 90 && box(d, 0x210003)->x == 166);
        CHECK(box(d, 0x210004)->width == 100 && box(d, 0x210005)->x == 110 &&
              box(d, 0x210006)->x == 220);
        CHECK(box(d, 0x210007)->y - box(d, 0x210004)->y == 46 && box(d, 0x210007)->height == 40);
        CHECK(box(d, 0x210008)->x == 110 && box(d, 0x210008)->width == 210 &&
              box(d, 0x210008)->height == 100);
        CHECK(browser_document_anchor(d, "autoB") == box(d, 0x21000a)->y);
        CHECK(box(d, 0x21000a)->x == 0 && box(d, 0x21000a)->y - box(d, 0x210009)->y == 50);
        CHECK(box(d, 0x21000b)->x == 220 && box(d, 0x21000b)->y == box(d, 0x21000d)->y);
        CHECK(box(d, 0x21000c)->x == 220 && box(d, 0x21000c)->y - box(d, 0x21000e)->y == 40);
        CHECK(box(d, 0x21000f)->width == 150 && box(d, 0x210010)->width == 50);
        CHECK(box(d, 0x210012)->x == 115 && box(d, 0x210012)->y - box(d, 0x210011)->y == 50);
        CHECK(box(d, 0x210013)->width == (width == 600 ? 295 : 300));
        CHECK(box(d, 0x210014)->y - box(d, 0x210013)->y == (width == 600 ? 0 : 40));
        CHECK(box(d, 0x210015)->height == 40 && box(d, 0x210016)->height == 80);
        CHECK(box(d, 0x210017)->width == 70 && box(d, 0x210018)->x == 75 &&
              box(d, 0x210019)->height == 30);
        CHECK(box(d, 0x21001a)->width == 100);
        CHECK(box(d, 0x21001b)->width == 155 && box(d, 0x21001c)->x == 165);
        CHECK(box(d, 0x21001d)->width == 100);
        CHECK(box(d, 0x21001e)->height == 100);
        CHECK(box(d, 0x21001f)->width == 0 && box(d, 0x210020)->width == 290);
        CHECK(box(d, 0x210021)->x == 40 && box(d, 0x210021)->y - box(d, 0x210022)->y == 20);
        CHECK(box(d, 0x210023)->height == 40);
        CHECK(box(d, 0x210024)->width == 30 && box(d, 0x210025)->width == 60);
        CHECK(box(d, 0x210026)->width == 20 && box(d, 0x210027)->width == 40);
        CHECK(!browser_document_truncated(d) && !*browser_document_warning(d));
    }
    browser_document_destroy(d);
    const char extreme[] =
        "<style>.g{display:grid;grid-template-rows:0.001fr 1000fr}"
        "#large{background:#123456}</style><div class=g><div>A</div><div id=large></div></div>";
    d = browser_document_parse((const uint8_t *)extreme, strlen(extreme), "http://test.invalid/",
                               0);
    CHECK(d);
    browser_document_layout(d, 600, fixed_width);
    CHECK(box(d, 0x123456) && box(d, 0x123456)->height == 65536);
    CHECK(browser_document_height(d) > 65536 && browser_document_height(d) < 70000);
    browser_document_destroy(d);
    d = NULL;
    CHECK(ph_browser_parser_memory() == parser_before && memory_get_used() == heap_before);
    console_writeln("BROWSER_GRID_PASS");
    return 0;
}
