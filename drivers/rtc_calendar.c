#include "rtc.h"

static const char *const month_names[] = {
    "?",     "January", "February", "March",     "April",   "May",      "June",
    "July",  "August",  "September", "October",  "November", "December"
};

static const char *const weekday_names[] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};

int rtc_is_leap(unsigned year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

unsigned rtc_days_in_month(unsigned year, unsigned month) {
    static const unsigned days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12)
        return 0;
    if (month == 2 && rtc_is_leap(year))
        return 29;
    return days[month];
}

unsigned rtc_day_of_year(unsigned year, unsigned month, unsigned day) {
    if (month < 1 || month > 12)
        return 0;
    unsigned total = 0;
    for (unsigned m = 1; m < month; m++)
        total += rtc_days_in_month(year, m);
    return total + day;
}

unsigned rtc_weekday(unsigned year, unsigned month, unsigned day) {
    /* Sakamoto's day-of-week algorithm; 0 = Sunday. */
    static const unsigned offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 1 || month > 12 || day < 1 || day > 31)
        return 0;
    unsigned y = year;
    if (month < 3)
        y--;
    return (y + y / 4 - y / 100 + y / 400 + offsets[month - 1] + day) % 7;
}

const char *rtc_month_name(unsigned month) {
    return month >= 1 && month <= 12 ? month_names[month] : month_names[0];
}

const char *rtc_weekday_name(unsigned weekday) {
    return weekday < 7 ? weekday_names[weekday] : weekday_names[0];
}

static int valid(const RTC_Time *t) {
    if (t->year < 1970 || t->year > 2199)
        return 0;
    if (t->month < 1 || t->month > 12)
        return 0;
    if (t->day < 1 || t->day > rtc_days_in_month(t->year, t->month))
        return 0;
    return t->hour < 24 && t->minute < 60 && t->second < 60;
}

static unsigned day_number(unsigned year, unsigned month, unsigned day) {
    unsigned days = 0;
    for (unsigned y = 1970; y < year; y++)
        days += rtc_is_leap(y) ? 366u : 365u;
    return days + rtc_day_of_year(year, month, day) - 1;
}

static unsigned second_of_day(const RTC_Time *t) {
    return t->hour * 3600u + t->minute * 60u + t->second;
}

unsigned rtc_seconds_between(const RTC_Time *a, const RTC_Time *b) {
    if (!a || !b || !valid(a) || !valid(b))
        return 86401u;
    unsigned da = day_number(a->year, a->month, a->day);
    unsigned db = day_number(b->year, b->month, b->day);
    unsigned sa = second_of_day(a), sb = second_of_day(b);
    if (da == db)
        return sa > sb ? sa - sb : sb - sa;
    if (db == da + 1)
        return (86400u - sa) + sb;
    if (da == db + 1)
        return (86400u - sb) + sa;
    return 86401u;
}
