#include "ph_convert.h"
#include "ph_libc.h"
#include <limits.h>
static int digit(unsigned char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    return 99;
}
int ph_isxdigit(int c) { return c >= 0 && c <= 255 && digit((unsigned char)c) < 16; }
int ph_toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static unsigned long parse(const char *s, char **end, int base, int signed_mode, int *neg,
                           int *overflow) {
    const char *p = s;
    unsigned long v = 0, limit;
    *neg = 0;
    *overflow = 0;
    if (end)
        *end = (char *)s;
    if (base != 0 && (base < 2 || base > 36)) {
        ph_errno = 22;
        return 0;
    }
    while (ph_isspace((unsigned char)*p))
        p++;
    if (*p == '-' || *p == '+') {
        *neg = *p == '-';
        p++;
    }
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') &&
        digit((unsigned char)p[2]) < 16) {
        base = 16;
        p += 2;
    }
    if (!base)
        base = *p == '0' ? 8 : 10;
    limit = signed_mode ? (unsigned long)LONG_MAX + (unsigned long)*neg : ULONG_MAX;
    const char *start = p;
    int d;
    while ((d = digit((unsigned char)*p)) < base) {
        if (v > limit / (unsigned long)base ||
            (v == limit / (unsigned long)base && (unsigned long)d > limit % (unsigned long)base))
            *overflow = 1;
        else if (!*overflow)
            v = v * (unsigned long)base + (unsigned long)d;
        p++;
    }
    if (p == start)
        return 0;
    if (end)
        *end = (char *)p;
    if (*overflow) {
        ph_errno = 34;
        return limit;
    }
    return v;
}
long ph_strtol(const char *s, char **end, int base) {
    int neg, ov;
    unsigned long v = parse(s, end, base, 1, &neg, &ov);
    if (neg) {
        if (v == (unsigned long)LONG_MAX + 1)
            return LONG_MIN;
        return -(long)v;
    }
    return (long)v;
}
unsigned long ph_strtoul(const char *s, char **end, int base) {
    int neg, ov;
    unsigned long v = parse(s, end, base, 0, &neg, &ov);
    return neg && !ov ? 0UL - v : v;
}
/* The stride is not the width. We learned that one the expensive way. */
