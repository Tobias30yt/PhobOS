#include <errno.h>
#include <limits.h>
#include <string.h>
#include <wchar.h>

size_t wcslen(const wchar_t *s) {
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}
int wcscmp(const wchar_t *a, const wchar_t *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (*a > *b) - (*a < *b);
}
int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n) {
    while (n && *a && *a == *b) {
        a++;
        b++;
        n--;
    }
    return n ? (*a > *b) - (*a < *b) : 0;
}
wchar_t *wcscpy(wchar_t *d, const wchar_t *s) {
    wchar_t *p = d;
    while ((*p++ = *s++)) {
    }
    return d;
}
wchar_t *wcsncpy(wchar_t *d, const wchar_t *s, size_t n) {
    size_t i = 0;
    while (i < n && s[i]) {
        d[i] = s[i];
        i++;
    }
    while (i < n)
        d[i++] = 0;
    return d;
}
wchar_t *wcscat(wchar_t *d, const wchar_t *s) {
    wcscpy(d + wcslen(d), s);
    return d;
}
wchar_t *wcschr(const wchar_t *s, wchar_t c) {
    do {
        if (*s == c)
            return (wchar_t *)s;
    } while (*s++);
    return NULL;
}
wchar_t *wcsrchr(const wchar_t *s, wchar_t c) {
    const wchar_t *p = NULL;
    do {
        if (*s == c)
            p = s;
    } while (*s++);
    return (wchar_t *)p;
}
wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n) {
    for (size_t i = 0; i < n; i++)
        d[i] = s[i];
    return d;
}
wchar_t *wmemmove(wchar_t *d, const wchar_t *s, size_t n) {
    if ((uintptr_t)d > (uintptr_t)s) {
        while (n) {
            n--;
            d[n] = s[n];
        }
    } else {
        for (size_t i = 0; i < n; i++)
            d[i] = s[i];
    }
    return d;
}
wchar_t *wmemset(wchar_t *d, wchar_t c, size_t n) {
    for (size_t i = 0; i < n; i++)
        d[i] = c;
    return d;
}
int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (a[i] != b[i])
            return (a[i] > b[i]) ? 1 : -1;
    return 0;
}
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (s[i] == c)
            return (wchar_t *)(s + i);
    return NULL;
}
wchar_t *wcstok(wchar_t *s, const wchar_t *delimiters, wchar_t **context) {
    if (!s)
        s = *context;
    if (!s)
        return NULL;
    while (*s && wcschr(delimiters, *s))
        s++;
    if (!*s) {
        *context = NULL;
        return NULL;
    }
    wchar_t *start = s;
    while (*s && !wcschr(delimiters, *s))
        s++;
    if (*s)
        *s++ = 0;
    else
        s = NULL;
    *context = s;
    return start;
}
static int digit(wchar_t c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    return 99;
}
long wcstol(const wchar_t *s, wchar_t **end, int base) {
    const wchar_t *p = s;
    if (end)
        *end = (wchar_t *)s;
    if (base && (base < 2 || base > 36)) {
        errno = EINVAL;
        return 0;
    }
    while (*p == ' ' || (*p >= 9 && *p <= 13))
        p++;
    int negative = *p == '-';
    if (*p == '-' || *p == '+')
        p++;
    if ((!base || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && digit(p[2]) < 16) {
        p += 2;
        base = 16;
    }
    if (!base)
        base = *p == '0' ? 8 : 10;
    const wchar_t *start = p;
    unsigned long value = 0, limit = (unsigned long)LONG_MAX + negative;
    int overflow = 0, d;
    while ((d = digit(*p)) < base) {
        if (value > limit / (unsigned)base ||
            (value == limit / (unsigned)base && (unsigned)d > limit % (unsigned)base))
            overflow = 1;
        else if (!overflow)
            value = value * (unsigned)base + (unsigned)d;
        p++;
    }
    if (p == start)
        return 0;
    if (end)
        *end = (wchar_t *)p;
    if (overflow) {
        errno = ERANGE;
        return negative ? LONG_MIN : LONG_MAX;
    }
    if (negative && value == (unsigned long)LONG_MAX + 1)
        return LONG_MIN;
    return negative ? -(long)value : (long)value;
}

/* The only libc locale is C (ASCII). CPython implements its own UTF-8 codec. */
size_t mbrtowc(wchar_t *d, const char *s, size_t n, mbstate_t *state) {
    if (!s) {
        if (state)
            memset(state, 0, sizeof *state);
        return 0;
    }
    if (!n)
        return (size_t)-2;
    if ((unsigned char)*s > 127) {
        errno = EILSEQ;
        return (size_t)-1;
    }
    if (d)
        *d = (unsigned char)*s;
    if (state)
        memset(state, 0, sizeof *state);
    return *s ? 1 : 0;
}
size_t wcrtomb(char *d, wchar_t c, mbstate_t *state) {
    if (!d) {
        if (state)
            memset(state, 0, sizeof *state);
        return 1;
    }
    if ((uint32_t)c > 127) {
        errno = EILSEQ;
        return (size_t)-1;
    }
    *d = (char)c;
    if (state)
        memset(state, 0, sizeof *state);
    return 1;
}
size_t mbstowcs(wchar_t *d, const char *s, size_t n) {
    size_t i = 0;
    while (!d || i < n) {
        wchar_t c;
        size_t r = mbrtowc(&c, s + i, 1, NULL);
        if (r == (size_t)-1)
            return r;
        if (d)
            d[i] = c;
        if (!c)
            break;
        i++;
    }
    return i;
}
size_t wcstombs(char *d, const wchar_t *s, size_t n) {
    size_t i = 0;
    while (!d || i < n) {
        char c;
        if (wcrtomb(&c, s[i], NULL) == (size_t)-1)
            return (size_t)-1;
        if (d)
            d[i] = c;
        if (!c)
            break;
        i++;
    }
    return i;
}
