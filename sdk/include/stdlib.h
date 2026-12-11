#ifndef PH_SDK_STDLIB_H
#define PH_SDK_STDLIB_H
#include <stddef.h>
int abs(int);
int atoi(const char *);
long labs(long);
long long llabs(long long);
char *getenv(const char *);
int setenv(const char *, const char *, int);
int unsetenv(const char *);
_Noreturn void abort(void);
_Noreturn void exit(int);
int atexit(void (*)(void));
void *malloc(size_t);
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
#endif
/* User pages get user permissions. Revolutionary, apparently. */
