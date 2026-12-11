#include "text.h"
#include "font.h"
#include "framebuffer.h"

void draw_char(int x, int y, char c, uint8_t color) {
    unsigned char index = (unsigned char)c;

    if (index >= 128)
        return;

    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            if (font[index][row] & (0x80 >> col)) {
                put_pixel(x + col, y + row, color);
            }
        }
    }
}

void draw_text(int x, int y, const char *text, uint8_t color) {
    while (*text) {
        draw_char(x, y, *text, color);

        x += 8;
        text++;
    }
}
/* No, the magic number is not a typo. It is just wearing a disguise. */
