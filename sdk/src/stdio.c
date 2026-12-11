#include "ph_libc.h"
#include <limits.h>
#include <stdio.h>
/* Opaque stream identities, never passed to ph_f* functions. */
static unsigned char in_tag, out_tag, err_tag;
FILE *stdin = (FILE *)&in_tag, *stdout = (FILE *)&out_tag, *stderr = (FILE *)&err_tag;
static int standard(FILE *f) { return f == stdin || f == stdout || f == stderr; }
FILE *fopen(const char *p, const char *m) { return ph_fopen(p, m); }
FILE *fdopen(int fd, const char *m) { return ph_fdopen(fd, m); }
/* Streams are unbuffered at this SDK layer; buffering is only a performance hint. */
void setbuf(FILE *f, char *buf) {
    (void)f;
    (void)buf;
}
int fclose(FILE *f) {
    if (!f || standard(f)) {
        ph_errno = 22;
        return EOF;
    }
    return ph_fclose(f);
}
size_t fread(void *p, size_t s, size_t n, FILE *f) {
    if (!s || !n)
        return 0;
    if (standard(f)) {
        ph_errno = 38;
        return 0;
    }
    return ph_fread(p, s, n, f);
}
size_t fwrite(const void *p, size_t s, size_t n, FILE *f) {
    if (!s || !n)
        return 0;
    if (n > SIZE_MAX / s) {
        ph_errno = 22;
        return 0;
    }
    if (f == stdout || f == stderr) {
        int64_t r = ph_write(f == stdout ? 1 : 2, p, s * n);
        return r < 0 ? 0 : (size_t)r / s;
    }
    if (f == stdin) {
        ph_errno = 38;
        return 0;
    }
    return ph_fwrite(p, s, n, f);
}
int fseek(FILE *f, long o, int w) {
    if (standard(f)) {
        ph_errno = 29;
        return -1;
    }
    return ph_fseek(f, o, w);
}
long ftell(FILE *f) {
    if (standard(f)) {
        ph_errno = 29;
        return -1;
    }
    return ph_ftell(f);
}
int feof(FILE *f) { return standard(f) ? 0 : ph_feof(f); }
int ferror(FILE *f) { return f == stdin ? 1 : standard(f) ? 0 : ph_ferror(f); }
int fflush(FILE *f) {
    if (!f || f == stdout || f == stderr)
        return 0;
    ph_errno = 38;
    return EOF;
}
int fgetc(FILE *f) {
    unsigned char c;
    return fread(&c, 1, 1, f) == 1 ? c : EOF;
}
int getchar(void) { return fgetc(stdin); }
int getc(FILE *f) { return fgetc(f); }
int fileno(FILE *f) {
    if (f == stdin)
        return 0;
    if (f == stdout)
        return 1;
    if (f == stderr)
        return 2;
    return ph_fileno(f);
}
int ungetc(int c, FILE *f) {
    if (standard(f)) {
        ph_errno = 38;
        return EOF;
    }
    return ph_ungetc(c, f);
}
void clearerr(FILE *f) {
    if (!standard(f))
        ph_clearerr(f);
}
void rewind(FILE *f) {
    (void)fseek(f, 0, SEEK_SET);
    clearerr(f);
}
char *fgets(char *s, int n, FILE *f) {
    if (!s || n <= 0) {
        ph_errno = 22;
        return NULL;
    }
    int i = 0;
    while (i < n - 1) {
        int c = fgetc(f);
        if (c == EOF)
            break;
        s[i++] = (char)c;
        if (c == '\n')
            break;
    }
    if (!i && n > 1)
        return NULL;
    s[i] = 0;
    return s;
}
int fputc(int c, FILE *f) {
    unsigned char b = c;
    return fwrite(&b, 1, 1, f) == 1 ? b : EOF;
}
int putchar(int c) { return fputc(c, stdout); }
int fputs(const char *s, FILE *f) {
    while (*s)
        if (fputc(*s++, f) == EOF)
            return EOF;
    return 0;
}
int puts(const char *s) { return fputs(s, stdout) == EOF || putchar('\n') == EOF ? EOF : 0; }
int fprintf(FILE *f, const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    int n = vfprintf(f, fmt, a);
    va_end(a);
    return n;
}
int printf(const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    int n = vfprintf(stdout, fmt, a);
    va_end(a);
    return n;
}
/* That `cld` is not decorative; string instructions have long memories. */
