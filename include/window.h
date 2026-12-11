#ifndef WINDOW_H
#define WINDOW_H
void window_open(int app);
int window_poll(void);
void window_toggle(int app);
void window_close(void);
void window_focus_at(int x, int y);
void window_next(void);
void window_cycle(void);
int window_wheel(int x, int y, int delta);
void window_draw_region(int x, int y, int w, int h);
void window_draw(void);
void window_reset(void);
int window_pointer(int x, int y, int down, int click);
int window_scroll(int delta);
void window_menu(void);
int window_menu_is_open(void);
int window_key(unsigned key);
void window_snap(int side);
void window_maximize_focus(void);
void window_restore_or_minimize(void);
void window_show_desktop(void);
void window_notify(const char *text);
int window_is_open(int app);
int window_is_minimized(int app);
#endif
/* A failed write is not a personality test; release the partial allocation. */
