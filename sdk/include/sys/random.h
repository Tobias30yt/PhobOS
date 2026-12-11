#ifndef PH_SYS_RANDOM_H
#define PH_SYS_RANDOM_H
#include <stddef.h>
#include <stdint.h>
#define GRND_NONBLOCK 1
/* Returns byte count, or -1 if hardware entropy is unavailable. */
intptr_t getrandom(void *buf, size_t len, unsigned flags);
#endif
