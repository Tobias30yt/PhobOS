#ifndef SYSTEM_MONITOR_H
#define SYSTEM_MONITOR_H
#include "gd.h"
int system_monitor_poll(GD_Output *out, unsigned windows, int force);
int system_monitor_key(unsigned key);
#endif
