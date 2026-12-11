/* Like the existing runtimetest/proctest commands, these run inside the actual
 * kernel. tools/test_browser.py supplies an isolated local HTTP fixture. */
#include "browser.h"
#include "console.h"
#include "memory.h"
#include <stdio.h>
#include <string.h>
static int fixed_width(uint32_t c) {
    (void)c;
    return 10;
}
static int fail(unsigned line) {
    console_write("BROWSER_TEST_FAIL line ");
    console_write_uint(line);
    console_putchar('\n');
    return -1;
}
#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr))                                                                               \
            return fail(__LINE__);                                                                 \
    } while (0)
static int model_tests(void) {
    size_t before = ph_browser_parser_memory();
    char url[BROWSER_URL];
    CHECK(!browser_url_resolve("http://example.test/a/b?old#x", "../c?q=1#z", url));
    CHECK(!strcmp(url, "http://example.test/c?q=1#z"));
    CHECK(!browser_url_resolve("https://example.test/a/b?old#x", "?new", url));
    CHECK(!strcmp(url, "https://example.test/a/b?new"));
    CHECK(!browser_url_resolve(NULL, "HTTP://EXAMPLE.TEST:80/a/../b", url));
    CHECK(!strcmp(url, "http://example.test/b"));
    CHECK(browser_url_resolve(NULL, "javascript:alert(1)", url));
    CHECK(browser_url_resolve(NULL, "http://user:pass@example.test/", url));
    CHECK(browser_url_resolve(NULL, "http://example.test/\r\nX", url));
    const char html[] = "<!doctype html><title>Test &amp; title</title><base href='/root/'>"
                        "<h1>Heading</h1><p>Gr\xc3\xbc\xc3\x9f"
                        "e &amp; &#65; "
                        "<a href='one'>one</a> and <a href='../two'>two</a>"
                        "<script>SECRET</script><span hidden>SECRET</span><style>SECRET</style>"
                        "<div id='target'><p>tail";
    for (unsigned iteration = 0; iteration < 20; iteration++) {
        BrowserDocument *d = browser_document_parse((const uint8_t *)html, strlen(html),
                                                    "http://example.test/start", 0);
        CHECK(d);
        CHECK(!strcmp(browser_document_title(d), "Test & title"));
        browser_document_layout(d, 600, fixed_width);
        CHECK(!strcmp(browser_document_link(d, 1), "http://example.test/root/one"));
        CHECK(!strcmp(browser_document_link(d, 2), "http://example.test/two"));
        unsigned count;
        const BrowserGlyph *g = browser_document_glyphs(d, &count);
        CHECK(count > 20);
        int umlaut = 0, sharp = 0, bold = 0, link1 = 0, link2 = 0;
        char visible[256];
        unsigned used = 0;
        for (unsigned i = 0; i < count; i++) {
            umlaut |= g[i].codepoint == 0xfc;
            sharp |= g[i].codepoint == 0xdf;
            bold |= g[i].bold;
            link1 |= g[i].link == 1;
            link2 |= g[i].link == 2;
            if (used < 255)
                visible[used++] = (char)(g[i].codepoint < 128 ? g[i].codepoint : '?');
        }
        visible[used] = 0;
        CHECK(umlaut && sharp && bold && link1 && link2);
        CHECK(!strstr(visible, "SECRET"));
        CHECK(browser_document_anchor(d, "target") > 0);
        int height = browser_document_height(d);
        browser_document_layout(d, 100, fixed_width);
        CHECK(browser_document_height(d) > height);
        browser_document_destroy(d);
    }
    uint8_t *large = kmalloc(128 * 1024 + 1);
    CHECK(large);
    memset(large, 'x', 128 * 1024 + 1);
    CHECK(!browser_document_parse(large, 128 * 1024 + 1, "http://example.test/", 0));
    BrowserDocument *d = browser_document_parse(large, 128 * 1024, "http://example.test/", 1);
    CHECK(d);
    browser_document_layout(d, 300, fixed_width);
    CHECK(browser_document_truncated(d));
    browser_document_destroy(d);
    for (unsigned i = 0; i < 1000; i++)
        memcpy(large + i * 5, "<div>", 5);
    d = browser_document_parse(large, 5000, "http://example.test/", 0);
    CHECK(d);
    browser_document_layout(d, 300, fixed_width);
    CHECK(browser_document_truncated(d));
    browser_document_destroy(d);
    kfree(large);
    CHECK(ph_browser_parser_memory() == before);
    console_writeln("BROWSER_MODEL_PASS");
    return 0;
}
static int css_script_tests(void) {
    size_t before = ph_browser_parser_memory(), heap = memory_get_used();
    const char html[] =
        "<title>CSS JS test</title><style>body{color:#123456}"
        ".card{padding:10px;width:180px;background-color:#112233;margin:5px}"
        ".limited{width:180px;max-width:50%;background-color:#223344}"
        ".rounded{border:2px solid #ff0000;border-radius:12px;font-style:italic}"
        ".row{display:flex;width:200px;gap:10px;justify-content:space-between}"
        ".item{width:50px;height:20px;background-color:#334455}"
        ".auto{display:flex;width:200px;gap:10px}"
        ".auto-item{flex:1;min-width:0;height:20px;background-color:#556677}"
        "#label{color:red!important}.card "
        ".label{color:blue}#hide{display:none}.large{font-size:30px}</style>"
        "<div class=card><p id=label class=label style='color:green'>Before</p>"
        "<p id=hide>HIDDEN</p><button id=inc>Click</button><span id=count>0</span></div>"
        "<div class=limited>Width test</div><div class=rounded>Slanted</div>"
        "<div class=row><div class=item>A</div><div class=item>B</div></div>"
        "<div class=auto><div class=auto-item>A</div><div class=auto-item>B</div></div>"
        "<script>let count=0;document.querySelector('#label').textContent='Ready';"
        "document.getElementById('inc').addEventListener('click',()=>{const "
        "out=document.getElementById('count');"
        "out.textContent=String(++count);out.classList.add('large');document.title='Clicked';});</"
        "script>";
    for (unsigned iteration = 0; iteration < 3; iteration++) {
        BrowserDocument *d =
            browser_document_parse((const uint8_t *)html, strlen(html), "http://test.invalid/", 0);
        CHECK(d);
        browser_document_activate(d);
        CHECK(!*browser_document_warning(d));
        browser_document_layout(d, 600, fixed_width);
        unsigned count;
        const BrowserGlyph *g = browser_document_glyphs(d, &count);
        unsigned click = 0;
        int red = 0, hidden = 0;
        for (unsigned i = 0; i < count; i++) {
            if (g[i].codepoint == 'R')
                red = g[i].color == 0xff0000;
            if (g[i].codepoint == 'H')
                hidden = 1;
            if (g[i].codepoint == 'C')
                click = g[i].action;
        }
        CHECK(red && !hidden && click);
        const BrowserBox *boxes = browser_document_boxes(d, &count);
        CHECK(count && boxes[0].background == 0x112233 && boxes[0].width == 200);
        int rounded = 0, italic = 0;
        for (unsigned i = 0; i < count; i++)
            if (boxes[i].border == 2 && boxes[i].radius == 12 && boxes[i].border_color == 0xff0000)
                rounded = 1;
        const BrowserGlyph *styled_glyphs = browser_document_glyphs(d, &count);
        for (unsigned i = 0; i < count; i++)
            if (styled_glyphs[i].codepoint == 'S' && styled_glyphs[i].italic)
                italic = 1;
        CHECK(rounded);
        CHECK(italic);
        browser_document_boxes(d, &count);
        int row_x[2], row_width[2], row_count = 0, auto_width[2], auto_count = 0;
        for (unsigned i = 0; i < count; i++) {
            if (boxes[i].background == 0x334455 && row_count < 2) {
                row_x[row_count] = boxes[i].x;
                row_width[row_count++] = boxes[i].width;
            }
            if (boxes[i].background == 0x556677 && auto_count < 2)
                auto_width[auto_count++] = boxes[i].width;
        }
        CHECK(row_count == 2 && row_x[1] - row_x[0] == 150 && row_width[0] == 50 &&
              row_width[1] == 50);
        CHECK(auto_count == 2 && auto_width[0] == 95 && auto_width[1] == 95);
        browser_document_layout(d, 200, fixed_width);
        boxes = browser_document_boxes(d, &count);
        int limited = 0;
        for (unsigned i = 0; i < count; i++)
            if (boxes[i].background == 0x223344)
                limited = boxes[i].width == 100;
        CHECK(limited);
        browser_document_click(d, click);
        CHECK(!strcmp(browser_document_title(d), "Clicked"));
        browser_document_layout(d, 600, fixed_width);
        g = browser_document_glyphs(d, &count);
        int enlarged = 0;
        for (unsigned i = 0; i < count; i++)
            if (g[i].codepoint == '1' && g[i].size == 30)
                enlarged = 1;
        CHECK(enlarged);
        CHECK(!browser_document_eval(
            d, "const "
               "el=document.createElement('p');el.id='added';el.textContent='Inserted';document."
               "body.appendChild(el);"
               "if(document.querySelectorAll('#added').length!==1)throw Error('query');"
               "Promise.resolve(7).then(v=>document.title='Promise '+v);"));
        CHECK(!strcmp(browser_document_title(d), "Promise 7"));
        CHECK(!browser_document_eval(
            d,
            "const old=document.querySelector('#added');document.body.innerHTML='<p "
            "id=new>New</p>';"
            "let caught=false;try{old.textContent='stale';}catch(e){caught=true;}if(!caught)throw "
            "Error('stale handle');"));
        CHECK(browser_document_eval(d, "throw new Error('test exception')") < 0);
        CHECK(!browser_document_eval(d, "document.title='Recovered'"));
        CHECK(!strcmp(browser_document_title(d), "Recovered"));
        CHECK(!browser_document_eval(
            d, "let limited=false;try{new "
               "ArrayBuffer(16*1024*1024)}catch(e){limited=true;}if(!limited)throw Error('heap "
               "limit');"
               "const big=2n**120n;if((big/3n)*3n+big%3n!==big)throw Error('BigInt division');"
               "if(Math.abs(Math.sin(Math.PI/2)-1)>1e-10||Math.log2(8)!==3)throw Error('Math');"));
        CHECK(browser_document_eval(d, "while(true){}") < 0);
        CHECK(strstr(browser_document_warning(d), "execution limit"));
        browser_document_destroy(d);
    }
    CHECK(ph_browser_parser_memory() == before);
    CHECK(memory_get_used() == heap);
    console_writeln("BROWSER_CSS_JS_PASS");
    return 0;
}
static int load(const char *base, const char *path) {
    char url[BROWSER_URL];
    snprintf(url, sizeof(url), "%s%s", base, path);
    if (browser_navigate(url))
        return -1;
    browser_poll();
    return 0;
}
static int network_tests(const char *base) {
    browser_init();
    CHECK(!load(base, "/first"));
    CHECK(!strcmp(browser_document_title(browser_document()), "Browser fixture"));
    browser_layout(700);
    CHECK(browser_document_link(browser_document(), 2));
    CHECK(!browser_open_link(2));
    browser_poll();
    CHECK(!strcmp(browser_document_title(browser_document()), "Second page"));
    CHECK(browser_history_available(-1));
    CHECK(!browser_back());
    browser_poll();
    CHECK(!strcmp(browser_document_title(browser_document()), "Browser fixture"));
    CHECK(!browser_forward());
    browser_poll();
    CHECK(!strcmp(browser_document_title(browser_document()), "Second page"));
    CHECK(!load(base, "/images"));
    browser_layout(100);
    unsigned image_count;
    const BrowserImage *images = browser_document_images(browser_document(), &image_count);
    CHECK(image_count == 1 && images[0].width == 50 && images[0].height == 25);
    CHECK(images[0].source_width == 64 && images[0].source_height == 32);
    CHECK(images[0].pixels[0] == 0xffff0000u);
    CHECK(!load(base, "/redirect"));
    CHECK(strstr(browser_url(), "/first"));
    BrowserDocument *previous_page = browser_document();
    CHECK(!load(base, "/first#target"));
    CHECK(browser_document() == previous_page);
    CHECK(!browser_reload());
    browser_poll();
    CHECK(browser_document() != previous_page);
    CHECK(strstr(browser_url(), "/first#target"));
    CHECK(!load(base, "/plain"));
    CHECK(!strcmp(browser_document_title(browser_document()), "Text document"));
    char previous[BROWSER_URL];
    strcpy(previous, browser_url());
    CHECK(!load(base, "/loop"));
    CHECK(!strcmp(previous, browser_url()));
    CHECK(!load(base, "/binary"));
    CHECK(!strcmp(previous, browser_url()));
    CHECK(!load(base, "/broken"));
    CHECK(!strcmp(previous, browser_url()));
    CHECK(browser_navigate("data:text/html,hi") < 0);
    CHECK(!strcmp(previous, browser_url()));
    CHECK(!load(base, "/first"));
    browser_layout(700);
    CHECK(!browser_navigate("about:home"));
    browser_poll();
    console_writeln("BROWSER_HTTP_PASS");
    return 0;
}
int browser_css_compat_tests(void);
int browser_grid_tests(void);
void command_browsertest(char *args) {
    if (model_tests() || css_script_tests() || browser_css_compat_tests() || browser_grid_tests())
        return;
    if (args && *args && network_tests(args))
        return;
    console_writeln("BROWSER_ALL_PASS");
}
