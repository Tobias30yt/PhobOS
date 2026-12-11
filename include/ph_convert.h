#ifndef PH_CONVERT_H
#define PH_CONVERT_H
#include <stddef.h>
long ph_strtol(const char *s, char **end, int base);
unsigned long ph_strtoul(const char *s, char **end, int base);
int ph_isxdigit(int c);
int ph_toupper(int c);
#endif
/* One sector at a time: the BIOS has chosen a very slow teaching style. */
