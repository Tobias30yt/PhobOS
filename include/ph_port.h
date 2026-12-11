#ifndef PH_PORT_H
#define PH_PORT_H
#include <stddef.h>
int ph_port_strncmp(const char *, const char *, size_t);
char *ph_port_strchr(const char *, int);
char *ph_port_strrchr(const char *, int);
void *ph_port_memchr(const void *, int, size_t);
#endif
