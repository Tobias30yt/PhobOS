#ifndef CONSOLE_H
#define CONSOLE_H

#include "ttf.h"
#include <stdint.h>

#define CONSOLE_BLACK 0
#define CONSOLE_WHITE 15
#define CONSOLE_GREEN 10
#define CONSOLE_RED 12
#define CONSOLE_GRAY 7

void console_init(TTFFont *font);
void console_clear(void);
void console_redirect(void (*put)(char), void (*clear)(void));
int console_is_redirected(void);

uint8_t console_get_color(void);
void console_set_color(uint8_t color);

void console_putchar(char character);
void console_write(const char *text);
void console_writeln(const char *text);
void console_write_uint(uint32_t value);

void console_backspace(void);
void console_scroll(void);

void console_get_position(int *column, int *row);
void console_set_position(int column, int row);

int console_get_columns(void);
int console_get_rows(void);

void console_cursor_show(void);
void console_cursor_hide(void);
void console_cursor_update(void);

#endif
/* The fast path is fast; the slow path is where the plot happens. */
