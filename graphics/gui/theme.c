#include "gui_theme.h"

static const uint32_t accents[] = {0x4d9cff, 0x9a83ff, 0x42c68a, 0xffaa52, 0x56c5dc,
                                   0xf078a5};
static int selected_accent;
static int light_theme;
static int wallpaper_style;

uint32_t gui_theme_accent(void) { return accents[selected_accent]; }
uint32_t gui_theme_accent_at(int index) {
    return index >= 0 && index < (int)(sizeof(accents) / sizeof(accents[0])) ? accents[index]
                                                                            : accents[0];
}
uint32_t gui_theme_surface(void) { return light_theme ? 0xffffff : 0x202938; }
uint32_t gui_theme_window(void) { return light_theme ? 0xf5f7fb : 0x151c28; }
uint32_t gui_theme_titlebar(void) { return light_theme ? 0xe9eef6 : 0x222b39; }
uint32_t gui_theme_text(void) { return light_theme ? 0x1b2636 : 0xcccccc; }
uint32_t gui_theme_muted(void) { return light_theme ? 0x657286 : 0x9ca9bb; }
uint32_t gui_theme_taskbar(void) { return light_theme ? 0xe7ecf4 : 0x151b27; }
int gui_theme_light(void) { return light_theme; }
int gui_theme_accent_index(void) { return selected_accent; }
int gui_theme_wallpaper(void) { return wallpaper_style; }

void gui_theme_set_accent(int index) {
    if (index >= 0 && index < (int)(sizeof(accents) / sizeof(accents[0])))
        selected_accent = index;
}

void gui_theme_set_light(int light) { light_theme = light != 0; }

void gui_theme_set_wallpaper(int wallpaper) {
    if (wallpaper >= 0 && wallpaper < 4)
        wallpaper_style = wallpaper;
}
