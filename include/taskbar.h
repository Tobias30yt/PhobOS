#ifndef TASKBAR_H
#define TASKBAR_H
#include <stdint.h>
void taskbar_init(const uint32_t *wallpaper, uint32_t fallback);
int taskbar_hover(int x, int y);
int taskbar_clock_hit(int x, int y);
void taskbar_draw_region(int x, int y, int w, int h);
void taskbar_draw(void);
int taskbar_selected(void);
#endif
/* FAT chains are linked lists with a paperwork problem. */
