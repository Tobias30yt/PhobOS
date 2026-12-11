/* Integer/string C formatting used during CPython bootstrap. Floating-point
 * and %n conversions return -1/ENOSYS until a complete formatter is ported. */
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef struct {
    char *buffer;
    size_t capacity, count;
    FILE *file;
    int error;
} sink;
static void emit(sink *out, const char *s, size_t n) {
    if (out->error)
        return;
    if (n > (size_t)INT_MAX - out->count) {
        out->error = EOVERFLOW;
        return;
    }
    if (out->file) {
        if (fwrite(s, 1, n, out->file) != n) {
            out->error = EIO;
            return;
        }
    } else if (out->capacity && out->count < out->capacity - 1) {
        size_t available = out->capacity - 1 - out->count;
        memcpy(out->buffer + out->count, s, n < available ? n : available);
    }
    out->count += n;
}
static void pad(sink *out, char c, int n) {
    if (n <= 0 || out->error)
        return;
    if (!out->file) {
        if ((size_t)n > (size_t)INT_MAX - out->count) {
            out->error = EOVERFLOW;
            return;
        }
        if (out->capacity && out->count < out->capacity - 1) {
            size_t available = out->capacity - 1 - out->count;
            memset(out->buffer + out->count, c, (size_t)n < available ? (size_t)n : available);
        }
        out->count += (size_t)n;
    } else {
        while (n-- && !out->error)
            emit(out, &c, 1);
    }
}
static int digits(const char **p) {
    int value = 0;
    while (**p >= '0' && **p <= '9') {
        int d = *(*p)++ - '0';
        if (value > (INT_MAX - d) / 10)
            return -1;
        value = value * 10 + d;
    }
    return value;
}
static int format(sink *out, const char *fmt, va_list args) {
    while (*fmt && !out->error) {
        if (*fmt != '%') {
            const char *start = fmt;
            while (*fmt && *fmt != '%')
                fmt++;
            emit(out, start, (size_t)(fmt - start));
            continue;
        }
        fmt++;
        int left = 0, plus = 0, space = 0, zero = 0, alternate = 0, width = 0, precision = -1;
        for (;;) {
            if (*fmt == '-')
                left = 1;
            else if (*fmt == '+')
                plus = 1;
            else if (*fmt == ' ')
                space = 1;
            else if (*fmt == '0')
                zero = 1;
            else if (*fmt == '#')
                alternate = 1;
            else
                break;
            fmt++;
        }
        if (*fmt == '*') {
            width = va_arg(args, int);
            fmt++;
            if (width == INT_MIN) {
                out->error = EOVERFLOW;
                break;
            }
            if (width < 0) {
                left = 1;
                width = -width;
            }
        } else
            width = digits(&fmt);
        if (width < 0) {
            out->error = EOVERFLOW;
            break;
        }
        if (*fmt == '.') {
            fmt++;
            if (*fmt == '*') {
                precision = va_arg(args, int);
                fmt++;
                if (precision < 0)
                    precision = -1;
            } else {
                precision = digits(&fmt);
                if (precision < 0) {
                    out->error = EOVERFLOW;
                    break;
                }
            }
        }
        enum { NONE, HH, H, L, LL, Z, T, J } length = NONE;
        if (*fmt == 'h') {
            fmt++;
            length = H;
            if (*fmt == 'h') {
                fmt++;
                length = HH;
            }
        } else if (*fmt == 'l') {
            fmt++;
            length = L;
            if (*fmt == 'l') {
                fmt++;
                length = LL;
            }
        } else if (*fmt == 'z') {
            fmt++;
            length = Z;
        } else if (*fmt == 't') {
            fmt++;
            length = T;
        } else if (*fmt == 'j') {
            fmt++;
            length = J;
        }
        char conversion = *fmt;
        if (conversion)
            fmt++;
        if (conversion == 's' || conversion == 'c' || conversion == '%') {
            const char *s;
            char c;
            size_t n;
            if (length != NONE) {
                out->error = ENOSYS;
                break;
            }
            if (conversion == 's') {
                s = va_arg(args, const char *);
                if (!s)
                    s = "(null)";
                n = 0;
                while ((precision < 0 || n < (size_t)precision) && s[n])
                    n++;
            } else {
                c = conversion == '%' ? '%' : (char)va_arg(args, int);
                s = &c;
                n = 1;
            }
            if (n > INT_MAX) {
                out->error = EOVERFLOW;
                break;
            }
            if (!left)
                pad(out, ' ', width - (int)n);
            emit(out, s, n);
            if (left)
                pad(out, ' ', width - (int)n);
            continue;
        }
        int signed_value = conversion == 'd' || conversion == 'i';
        if (!signed_value && conversion != 'u' && conversion != 'o' && conversion != 'x' &&
            conversion != 'X' && conversion != 'p') {
            out->error = conversion ? ENOSYS : EINVAL;
            break;
        }
        uintmax_t value;
        int negative = 0;
        if (conversion == 'p') {
            value = (uintptr_t)va_arg(args, void *);
            alternate = 1;
        } else if (signed_value) {
            intmax_t v;
            switch (length) {
            case L:
                v = va_arg(args, long);
                break;
            case LL:
                v = va_arg(args, long long);
                break;
            case Z:
            case T:
                v = va_arg(args, ptrdiff_t);
                break;
            case J:
                v = va_arg(args, intmax_t);
                break;
            default:
                v = va_arg(args, int);
                if (length == H)
                    v = (short)v;
                if (length == HH)
                    v = (signed char)v;
                break;
            }
            negative = v < 0;
            value = negative ? 0 - (uintmax_t)v : (uintmax_t)v;
        } else {
            switch (length) {
            case L:
                value = va_arg(args, unsigned long);
                break;
            case LL:
                value = va_arg(args, unsigned long long);
                break;
            case Z:
            case T:
                value = va_arg(args, size_t);
                break;
            case J:
                value = va_arg(args, uintmax_t);
                break;
            default:
                value = va_arg(args, unsigned int);
                if (length == H)
                    value = (unsigned short)value;
                if (length == HH)
                    value = (unsigned char)value;
                break;
            }
        }
        unsigned base = conversion == 'o'                                               ? 8
                        : (conversion == 'x' || conversion == 'X' || conversion == 'p') ? 16
                                                                                        : 10;
        const char *alphabet = conversion == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
        char number[65], prefix[3];
        int count = 0, prefix_len = 0;
        uintmax_t original = value;
        if (value || precision != 0) {
            do {
                number[count++] = alphabet[value % base];
                value /= base;
            } while (value);
        }
        if (signed_value) {
            if (negative)
                prefix[prefix_len++] = '-';
            else if (plus)
                prefix[prefix_len++] = '+';
            else if (space)
                prefix[prefix_len++] = ' ';
        }
        if (alternate && base == 16 && (original || conversion == 'p')) {
            prefix[prefix_len++] = '0';
            prefix[prefix_len++] = conversion == 'X' ? 'X' : 'x';
        }
        if (alternate && base == 8 && (count == 0 || number[count - 1] != '0') &&
            precision <= count)
            precision = count + 1;
        int zeros = precision > count ? precision - count : 0;
        if (zeros > INT_MAX - count - prefix_len) {
            out->error = EOVERFLOW;
            break;
        }
        int field = prefix_len + zeros + count, padding = width > field ? width - field : 0;
        if (!left && !(zero && precision < 0))
            pad(out, ' ', padding);
        emit(out, prefix, (size_t)prefix_len);
        if (!left && zero && precision < 0)
            pad(out, '0', padding);
        pad(out, '0', zeros);
        while (count)
            emit(out, &number[--count], 1);
        if (left)
            pad(out, ' ', padding);
    }
    if (!out->file && out->capacity)
        out->buffer[out->count < out->capacity ? out->count : out->capacity - 1] = 0;
    if (out->error) {
        errno = out->error;
        return -1;
    }
    return (int)out->count;
}
int vsnprintf(char *s, size_t n, const char *fmt, va_list args) {
    if ((n && !s) || !fmt) {
        errno = EINVAL;
        return -1;
    }
    sink out = {.buffer = s, .capacity = n};
    va_list copy;
    va_copy(copy, args);
    int result = format(&out, fmt, copy);
    va_end(copy);
    return result;
}
int snprintf(char *s, size_t n, const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    int result = vsnprintf(s, n, fmt, a);
    va_end(a);
    return result;
}
int vsprintf(char *s, const char *fmt, va_list a) { return vsnprintf(s, SIZE_MAX, fmt, a); }
int sprintf(char *s, const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    int result = vsprintf(s, fmt, a);
    va_end(a);
    return result;
}
int vfprintf(FILE *f, const char *fmt, va_list a) {
    if (!f || !fmt) {
        errno = EINVAL;
        return -1;
    }
    sink out = {.file = f};
    va_list copy;
    va_copy(copy, a);
    int result = format(&out, fmt, copy);
    va_end(copy);
    return result;
}
