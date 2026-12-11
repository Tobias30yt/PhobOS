#ifndef GUI_THEME_H
#define GUI_THEME_H

#include <stdint.h>

uint32_t gui_theme_accent(void);
uint32_t gui_theme_accent_at(int index);
uint32_t gui_theme_surface(void);
uint32_t gui_theme_window(void);
uint32_t gui_theme_titlebar(void);
uint32_t gui_theme_text(void);
uint32_t gui_theme_muted(void);
uint32_t gui_theme_taskbar(void);
int gui_theme_light(void);
int gui_theme_accent_index(void);
int gui_theme_wallpaper(void);
void gui_theme_set_accent(int index);
void gui_theme_set_light(int light);
void gui_theme_set_wallpaper(int wallpaper);

#endif
