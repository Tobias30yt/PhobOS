#ifndef GD_H
#define GD_H
#define GD_LINES 64
#define GD_COLUMNS 96
typedef struct {
    unsigned count;
    char lines[GD_LINES][GD_COLUMNS];
} GD_Output;
int gd_collect(const char *name, GD_Output *target);
int gd_run(const char *name);
#endif
