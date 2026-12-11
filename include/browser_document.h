#ifndef PH_BROWSER_DOCUMENT_H
#define PH_BROWSER_DOCUMENT_H
#include <stddef.h>
#include <stdint.h>
#define BROWSER_URL 2048
#define BROWSER_GLYPHS 32768
#define BROWSER_LINKS 128
typedef struct {
    uint32_t codepoint;
    int x, y;
    uint16_t link;
    uint8_t bold;
    uint8_t underline;
    uint8_t italic;
    uint16_t size, action;
    uint32_t color;
} BrowserGlyph;
typedef struct {
    int x, y, width, height, border, radius;
    uint32_t background, border_color;
    uint16_t action;
} BrowserBox;
typedef struct {
    int x, y, width, height;
    uint32_t source_width, source_height;
    const uint32_t *pixels;
    uint16_t link, action;
} BrowserImage;
typedef struct BrowserDocument BrowserDocument;
/* Renderer-neutral document: the DOM remains owned until destroy. */
BrowserDocument *browser_document_parse(const uint8_t *html, size_t length, const char *url,
                                        int plain);
void browser_document_destroy(BrowserDocument *doc);
void browser_document_layout(BrowserDocument *doc, int width, int (*measure)(uint32_t));
const BrowserGlyph *browser_document_glyphs(BrowserDocument *doc, unsigned *count);
const char *browser_document_title(BrowserDocument *doc);
const char *browser_document_link(BrowserDocument *doc, unsigned link);
int browser_document_height(BrowserDocument *doc);
int browser_document_truncated(BrowserDocument *doc);
int browser_document_anchor(BrowserDocument *doc, const char *fragment);
int browser_url_resolve(const char *base, const char *input, char out[BROWSER_URL]);
size_t ph_browser_parser_memory(void);
const BrowserBox *browser_document_boxes(BrowserDocument *, unsigned *count);
const BrowserImage *browser_document_images(BrowserDocument *, unsigned *count);
void browser_document_activate(BrowserDocument *);
int browser_document_tick(BrowserDocument *);
int browser_document_click(BrowserDocument *, unsigned action);
const char *browser_document_warning(BrowserDocument *);
int browser_document_eval(BrowserDocument *, const char *script);
#endif
