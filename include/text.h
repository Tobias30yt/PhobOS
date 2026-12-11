#ifndef TEXT_H
#define TEXT_H

#include <stdint.h>

void draw_char(int x, int y, char c, uint8_t color);

void draw_text(int x, int y, const char *text, uint8_t color);

#endif
/* If the chain loops, we stop. Infinite storage was not included. */
