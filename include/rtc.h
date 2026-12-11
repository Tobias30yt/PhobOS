#ifndef PHOBOS_RTC_H
#define PHOBOS_RTC_H

typedef struct {
    unsigned year;   /* Full year, for example 2026. */
    unsigned month;  /* 1 .. 12 */
    unsigned day;    /* 1 .. 31 */
    unsigned hour;   /* 0 .. 23 */
    unsigned minute; /* 0 .. 59 */
    unsigned second; /* 0 .. 59 */
} RTC_Time;

/* Reads the CMOS real-time clock. Returns 0 on success and -1 when no
 * stable, plausible value could be obtained. */
int rtc_read(RTC_Time *out);

/* Calendar helpers shared by the Clock app and the host model tests. */
int rtc_is_leap(unsigned year);
unsigned rtc_days_in_month(unsigned year, unsigned month);
unsigned rtc_day_of_year(unsigned year, unsigned month, unsigned day);
unsigned rtc_weekday(unsigned year, unsigned month, unsigned day); /* 0 = Sunday */
const char *rtc_month_name(unsigned month);
const char *rtc_weekday_name(unsigned weekday);

/* Absolute difference in seconds between two timestamps, allowing for a
 * midnight, month or year rollover. Returns 86401 when the values are more
 * than one day apart or either value is not a valid date and time. */
unsigned rtc_seconds_between(const RTC_Time *a, const RTC_Time *b);

#endif
