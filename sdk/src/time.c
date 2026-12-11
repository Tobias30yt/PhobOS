#include "ph_posix.h"
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <time.h>
void tzset(void) { /* UTC is the only supported timezone. */ }
int nanosleep(const struct timespec *req, struct timespec *remaining) {
    if (!req || req->tv_sec < 0 || req->tv_nsec < 0 || req->tv_nsec >= 1000000000) {
        errno = EINVAL;
        return -1;
    }
    time_t seconds = req->tv_sec;
    while (seconds > 3600) {
        ph_sleep_ms(3600000);
        seconds -= 3600;
    }
    ph_sleep_ms((uint32_t)seconds * 1000 + (uint32_t)((req->tv_nsec + 999999) / 1000000));
    if (remaining) {
        remaining->tv_sec = 0;
        remaining->tv_nsec = 0;
    }
    return 0;
}

/* No RTC/CPU accounting yet: never present uptime as Unix wall time. */
time_t time(time_t *out) {
    if (out)
        *out = -1;
    errno = ENOSYS;
    return -1;
}
clock_t clock(void) {
    errno = ENOSYS;
    return -1;
}
int clock_gettime(clockid_t id, struct timespec *out) {
    if (!out) {
        errno = EINVAL;
        return -1;
    }
    if (id == CLOCK_REALTIME) {
        errno = ENOSYS;
        return -1;
    }
    if (id != CLOCK_MONOTONIC) {
        errno = EINVAL;
        return -1;
    }
    return ph_clock_gettime(&out->tv_sec, &out->tv_nsec);
}
double difftime(time_t end, time_t start) {
    if (end >= start)
        return (double)((uint64_t)end - (uint64_t)start);
    return -(double)((uint64_t)start - (uint64_t)end);
}
int clock_getres(clockid_t id, struct timespec *out) {
    if (id == CLOCK_REALTIME) {
        errno = ENOSYS;
        return -1;
    }
    if (id != CLOCK_MONOTONIC) {
        errno = EINVAL;
        return -1;
    }
    if (out) {
        out->tv_sec = 0;
        out->tv_nsec = 1000000;
    }
    return 0;
}
static int leap(int64_t y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }
static const int month_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
/* 2000-01-01 starts a complete 400-year Gregorian cycle. */
static struct tm *convert(time_t value, struct tm *out) {
    int64_t days = value / 86400, seconds = value % 86400;
    if (seconds < 0) {
        seconds += 86400;
        days--;
    }
    int64_t weekday = (days + 4) % 7;
    if (weekday < 0)
        weekday += 7;
    days -= 10957;
    int64_t cycles = days / 146097, rest = days % 146097;
    if (rest < 0) {
        rest += 146097;
        cycles--;
    }
    int64_t year = 2000 + cycles * 400;
    while (rest >= 365 + leap(year)) {
        rest -= 365 + leap(year);
        year++;
    }
    if (year - 1900 < INT_MIN || year - 1900 > INT_MAX) {
        errno = EOVERFLOW;
        return NULL;
    }
    out->tm_year = (int)(year - 1900);
    out->tm_yday = (int)rest;
    int month = 0;
    while (rest >= month_days[month] + (month == 1 && leap(year))) {
        rest -= month_days[month] + (month == 1 && leap(year));
        month++;
    }
    out->tm_mon = month;
    out->tm_mday = (int)rest + 1;
    out->tm_wday = (int)weekday;
    out->tm_hour = (int)(seconds / 3600);
    out->tm_min = (int)(seconds / 60 % 60);
    out->tm_sec = (int)(seconds % 60);
    out->tm_isdst = 0;
    return out;
}
struct tm *gmtime(const time_t *value) {
    static struct tm result;
    if (!value) {
        errno = EINVAL;
        return NULL;
    }
    return convert(*value, &result);
}
/* PhobOS currently has one timezone: UTC, without daylight saving. */
struct tm *localtime(const time_t *value) { return gmtime(value); }
struct tm *gmtime_r(const time_t *value, struct tm *out) {
    if (!value || !out) {
        errno = EINVAL;
        return NULL;
    }
    return convert(*value, out);
}
struct tm *localtime_r(const time_t *value, struct tm *out) { return gmtime_r(value, out); }
time_t mktime(struct tm *value) {
    if (!value) {
        errno = EINVAL;
        return -1;
    }
    int64_t year = (int64_t)value->tm_year + 1900, month = value->tm_mon;
    year += month / 12;
    month %= 12;
    if (month < 0) {
        month += 12;
        year--;
    }
    int64_t delta = year - 2000, cycles = delta / 400, remainder = delta % 400;
    if (remainder < 0) {
        remainder += 400;
        cycles--;
    }
    int64_t days = 10957 + cycles * 146097, y = 2000 + cycles * 400;
    for (int64_t i = 0; i < remainder; i++)
        days += 365 + leap(y + i);
    for (int i = 0; i < month; i++)
        days += month_days[i] + (i == 1 && leap(year));
    days += (int64_t)value->tm_mday - 1;
    time_t result =
        days * 86400 + (int64_t)value->tm_hour * 3600 + (int64_t)value->tm_min * 60 + value->tm_sec;
    struct tm normalized;
    if (!convert(result, &normalized))
        return -1;
    *value = normalized;
    return result;
}
/* Common C-locale formats. Unsupported specifiers fail explicitly. */
size_t strftime(char *out, size_t cap, const char *format, const struct tm *value) {
    static const char *wd[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                               "Thursday", "Friday", "Saturday"};
    static const char *mo[] = {"January",   "February", "March",    "April",
                               "May",       "June",     "July",     "August",
                               "September", "October",  "November", "December"};
    size_t used = 0;
    if (!out || !format || !value) {
        errno = EINVAL;
        return 0;
    }
    for (; *format; format++) {
        char buf[32], c = *format;
        const char *s = buf;
        size_t len = 1;
        buf[0] = c;
        if (c == '%') {
            c = *++format;
            int64_t number = 0;
            int width = 2;
            char pad = '0';
            int numeric = 1;
            switch (c) {
            case 'Y':
                number = (int64_t)value->tm_year + 1900;
                width = 4;
                break;
            case 'y':
                number = ((int64_t)value->tm_year + 1900) % 100;
                break;
            case 'C':
                number = ((int64_t)value->tm_year + 1900) / 100;
                break;
            case 'm':
                number = value->tm_mon + 1;
                break;
            case 'd':
            case 'e':
                number = value->tm_mday;
                if (c == 'e')
                    pad = ' ';
                break;
            case 'H':
                number = value->tm_hour;
                break;
            case 'I':
                number = value->tm_hour % 12;
                if (!number)
                    number = 12;
                break;
            case 'M':
                number = value->tm_min;
                break;
            case 'S':
                number = value->tm_sec;
                break;
            case 'j':
                number = value->tm_yday + 1;
                width = 3;
                break;
            case 'w':
                number = value->tm_wday;
                width = 1;
                break;
            case 'u':
                number = value->tm_wday ? value->tm_wday : 7;
                width = 1;
                break;
            case 'a':
            case 'A':
                if (value->tm_wday < 0 || value->tm_wday > 6)
                    goto invalid;
                s = wd[value->tm_wday];
                len = c == 'a' ? 3 : strlen(s);
                numeric = 0;
                break;
            case 'b':
            case 'B':
            case 'h':
                if (value->tm_mon < 0 || value->tm_mon > 11)
                    goto invalid;
                s = mo[value->tm_mon];
                len = c == 'B' ? strlen(s) : 3;
                numeric = 0;
                break;
            case 'p':
                s = value->tm_hour < 12 ? "AM" : "PM";
                len = 2;
                numeric = 0;
                break;
            case 'z':
                s = "+0000";
                len = 5;
                numeric = 0;
                break;
            case 'Z':
                s = "UTC";
                len = 3;
                numeric = 0;
                break;
            case '%':
                buf[0] = '%';
                numeric = 0;
                break;
            case 'n':
                buf[0] = '\n';
                numeric = 0;
                break;
            case 't':
                buf[0] = '\t';
                numeric = 0;
                break;
            case 'F':
            case 'T':
            case 'R':
            case 'D':
            case 'x':
            case 'X':
            case 'c':
            case 'r': {
                const char *nested = c == 'F'                 ? "%Y-%m-%d"
                                     : c == 'R'               ? "%H:%M"
                                     : (c == 'D' || c == 'x') ? "%m/%d/%y"
                                     : c == 'c'               ? "%a %b %e %H:%M:%S %Y"
                                     : c == 'r'               ? "%I:%M:%S %p"
                                                              : "%H:%M:%S";
                len = strftime(buf, sizeof buf, nested, value);
                if (!len)
                    return 0;
                numeric = 0;
                break;
            }
            default:
                errno = ENOSYS;
                return 0;
            }
            if (numeric) {
                char reverse[24];
                int n = 0;
                int negative = number < 0;
                if (negative)
                    number = -number;
                do {
                    reverse[n++] = (char)('0' + number % 10);
                    number /= 10;
                } while (number);
                len = 0;
                if (negative)
                    buf[len++] = '-';
                while ((int)len + n < width)
                    buf[len++] = pad;
                while (n)
                    buf[len++] = reverse[--n];
            }
        }
        if (used >= cap || len >= cap - used)
            return 0;
        memcpy(out + used, s, len);
        used += len;
    }
    if (used >= cap)
        return 0;
    out[used] = 0;
    return used;
invalid:
    errno = EINVAL;
    return 0;
}
/* The error path halts instead of improvising. A rare moment of discipline. */
