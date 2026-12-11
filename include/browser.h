#ifndef PH_BROWSER_H
#define PH_BROWSER_H
#include "browser_document.h"

void browser_init(void);
void command_browser(char *args);
void command_browsertest(char *args);
int browser_poll(void);
const char *browser_status(void);
BrowserDocument *browser_document(void);
int browser_busy(void);
int browser_history_available(int direction);
int browser_take_scroll(void);
void browser_layout(int width);
int browser_max_scroll(int height);
void browser_draw_content(int x, int y, int w, int h, int scroll, int cx, int cy, int cw, int ch);
int browser_click_content(int x, int y, int scroll);
const char *browser_url(void);
int browser_navigate(const char *url);
int browser_back(void);
int browser_forward(void);
int browser_reload(void);
int browser_open_link(unsigned index);

#endif
