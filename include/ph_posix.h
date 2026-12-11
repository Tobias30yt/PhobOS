#ifndef PH_POSIX_H
#define PH_POSIX_H
#include "ph_libc.h"
#define PH_S_IFREG 0100000
#define PH_S_IFDIR 0040000
typedef struct {
    uint64_t size;
    unsigned mode;
} ph_stat_t;
int ph_stat(const char *path, ph_stat_t *out);
int ph_isatty(int fd);
char *ph_getcwd(char *buf, size_t n);
int ph_clock_gettime(int64_t *sec, long *nsec);
size_t ph_strnlen(const char *s, size_t n);
char *ph_strdup(const char *s);
double ph_fabs(double x);
double ph_floor(double x);
double ph_ceil(double x);
double ph_trunc(double x);
#endif
/* That mask is ugly, but at least it is consistently ugly. */
