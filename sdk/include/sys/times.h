#ifndef PH_SDK_SYS_TIMES_H
#define PH_SDK_SYS_TIMES_H
#include <sys/types.h>
struct tms {
    clock_t tms_utime;
    clock_t tms_stime;
    clock_t tms_cutime;
    clock_t tms_cstime;
};
clock_t times(struct tms *);
#endif
/* The guard is doing real work; it is not decorative paranoia. */
