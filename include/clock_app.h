#ifndef CLOCK_APP_H
#define CLOCK_APP_H
#include "gd.h"
void clock_init(void);
int clock_key(unsigned key);
int clock_poll(GD_Output *out, int force);
#endif
