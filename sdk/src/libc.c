/* Optional kernel-linked SDK adapter; never link into isolated user programs. */
#include "ph_convert.h"
#include "ph_port.h"
#include "ph_posix.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
void *malloc(size_t n) { return ph_malloc(n); }
void *calloc(size_t n, size_t s) { return ph_calloc(n, s); }
void *realloc(void *p, size_t n) { return ph_realloc(p, n); }
void free(void *p) { ph_free(p); }
int abs(int x) { return x < 0 ? -x : x; }
long labs(long x) { return x < 0 ? -x : x; }
long long llabs(long long x) { return x < 0 ? -x : x; }
long strtol(const char *s, char **e, int b) { return ph_strtol(s, e, b); }
int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
unsigned long strtoul(const char *s, char **e, int b) { return ph_strtoul(s, e, b); }
int strcmp(const char *a, const char *b) { return ph_strcmp(a, b); }
int strncmp(const char *a, const char *b, size_t n) { return ph_port_strncmp(a, b, n); }
char *strchr(const char *s, int c) { return ph_port_strchr(s, c); }
char *strrchr(const char *s, int c) { return ph_port_strrchr(s, c); }
void *memchr(const void *p, int c, size_t n) { return ph_port_memchr(p, c, n); }
size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}
void *memcpy(void *d, const void *s, size_t n) {
    unsigned char *a = d;
    const unsigned char *b = s;
    for (size_t i = 0; i < n; i++)
        a[i] = b[i];
    return d;
}
void *memmove(void *d, const void *s, size_t n) {
    unsigned char *a = d;
    const unsigned char *b = s;
    if ((uintptr_t)a > (uintptr_t)b) {
        while (n) {
            n--;
            a[n] = b[n];
        }
    } else
        for (size_t i = 0; i < n; i++)
            a[i] = b[i];
    return d;
}
void *memset(void *d, int c, size_t n) {
    unsigned char *a = d;
    for (size_t i = 0; i < n; i++)
        a[i] = (unsigned char)c;
    return d;
}
int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *x = a, *y = b;
    for (size_t i = 0; i < n; i++)
        if (x[i] != y[i])
            return x[i] - y[i];
    return 0;
}
int isdigit(int c) { return ph_isdigit(c); }
int isalpha(int c) { return ph_isalpha(c); }
int isspace(int c) { return ph_isspace(c); }
int isxdigit(int c) { return ph_isxdigit(c); }
int tolower(int c) { return ph_tolower(c); }
int toupper(int c) { return ph_toupper(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int isprint(int c) { return c >= 32 && c <= 126; }
int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
int isgraph(int c) { return c >= 33 && c <= 126; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int isblank(int c) { return c == ' ' || c == '\t'; }
double sqrt(double x) { return ph_sqrt(x); }
double fabs(double x) { return ph_fabs(x); }
double floor(double x) { return ph_floor(x); }
float floorf(float x) { return (float)ph_floor((double)x); }
double ceil(double x) { return ph_ceil(x); }
double trunc(double x) { return ph_trunc(x); }
/* The stack alignment is for the ABI. The ABI is not flexible about brunch. */
