#include "console.h"
#include "rtc.h"
#include <stdio.h>

static int plausible(const RTC_Time *t) {
    if (t->year < 1970 || t->year > 2199)
        return 0;
    if (t->month < 1 || t->month > 12)
        return 0;
    if (t->day < 1 || t->day > rtc_days_in_month(t->year, t->month))
        return 0;
    return t->hour < 24 && t->minute < 60 && t->second < 60;
}

void command_clocktest(char *args) {
    (void)args;
    RTC_Time first, second;
    if (rtc_read(&first) || rtc_read(&second)) {
        console_writeln("CLOCK RTC FAIL: CMOS read failed");
        return;
    }
    if (!plausible(&first) || !plausible(&second)) {
        console_writeln("CLOCK RTC FAIL: implausible date or time");
        return;
    }
    unsigned distance = rtc_seconds_between(&first, &second);
    if (distance > 5) {
        char text[80];
        snprintf(text, sizeof(text), "CLOCK RTC FAIL: inconsistent reads (%u s apart)",
                 distance);
        console_writeln(text);
        return;
    }
    char text[80];
    snprintf(text, sizeof(text), "RTC: %04u-%02u-%02u %02u:%02u:%02u (local time)",
             second.year, second.month, second.day, second.hour, second.minute,
             second.second);
    console_writeln(text);
    console_writeln("CLOCK RTC PASS");
}
