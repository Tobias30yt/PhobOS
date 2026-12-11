#include "cursor.h"
#include "framebuffer.h"
static const char cursor_bitmap[CURSOR_HEIGHT][CURSOR_WIDTH + 1] = {
    "X...........", "XX..........", "XOX.........", "XOOX........", "XOOOX.......", "XOOOOX......",
    "XOOOOOX.....", "XOOOOOOX....", "XOOOOOOOX...", "XOOOOOOOOX..", "XOOOOOOOOOX.", "XOOOOXXXXXXX",
    "XOOXOX......", "XOX.OX......", "XX...OX.....", "X....OX.....", ".....OX.....", "......X....."};
void cursor_draw(int x, int y) {
    for (int row = 0; row < CURSOR_HEIGHT; row++)
        for (int col = 0; col < CURSOR_WIDTH; col++) {
            char pixel = cursor_bitmap[row][col];
            if (pixel == 'X')
                put_pixel_rgb(x + col, y + row, RGB(0, 0, 0));
            else if (pixel == 'O')
                put_pixel_rgb(x + col, y + row, RGB(255, 255, 255));
        }
}
