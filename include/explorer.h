#ifndef EXPLORER_H
#define EXPLORER_H
#include "gd.h"
enum { EXPLORER_UP, EXPLORER_FOLDER, EXPLORER_TEXT, EXPLORER_REFRESH,
       EXPLORER_SAVE, EXPLORER_CANCEL };
void explorer_init(void);
void explorer_render(GD_Output *output, unsigned columns);
void explorer_action(int action);
void explorer_click(int row);
int explorer_key(unsigned key);
int explorer_modal(void);
int explorer_selected_row(void);
int explorer_cursor_row(void);
const char *explorer_status(void);
const char *explorer_primary_label(void);
int explorer_scroll_preview(int delta);
#endif
