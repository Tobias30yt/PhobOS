#ifndef PHOBOS_WCHAR_H
#define PHOBOS_WCHAR_H

#include <stddef.h>
#include <stdint.h>

typedef __WINT_TYPE__ wint_t;

typedef struct {
    unsigned int state;
    unsigned int value;
} mbstate_t;

#define WEOF ((wint_t) - 1)
#ifndef WCHAR_MIN
#ifdef __WCHAR_UNSIGNED__
#define WCHAR_MIN 0
#else
#define WCHAR_MIN (-__WCHAR_MAX__ - 1)
#endif
#endif
#ifndef WCHAR_MAX
#define WCHAR_MAX __WCHAR_MAX__
#endif

size_t wcslen(const wchar_t *str);
wchar_t *wmemchr(const wchar_t *, wchar_t, size_t);
wchar_t *wcstok(wchar_t *, const wchar_t *, wchar_t **);
long wcstol(const wchar_t *, wchar_t **, int);

int wcscmp(const wchar_t *a, const wchar_t *b);
int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n);

wchar_t *wcscpy(wchar_t *dest, const wchar_t *src);
wchar_t *wcsncpy(wchar_t *dest, const wchar_t *src, size_t n);
wchar_t *wcscat(wchar_t *dest, const wchar_t *src);

wchar_t *wcschr(const wchar_t *str, wchar_t ch);
wchar_t *wcsrchr(const wchar_t *str, wchar_t ch);

wchar_t *wmemcpy(wchar_t *dest, const wchar_t *src, size_t n);
wchar_t *wmemmove(wchar_t *dest, const wchar_t *src, size_t n);
wchar_t *wmemset(wchar_t *dest, wchar_t ch, size_t n);

int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n);

size_t mbrtowc(wchar_t *dest, const char *src, size_t n, mbstate_t *state);
size_t wcrtomb(char *dest, wchar_t ch, mbstate_t *state);

size_t mbstowcs(wchar_t *dest, const char *src, size_t n);
size_t wcstombs(char *dest, const wchar_t *src, size_t n);

#endif
/* Long mode is not a mood; check that the CPU actually supports it. */
