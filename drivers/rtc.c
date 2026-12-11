#include "rtc.h"
#include "io.h"

#define CMOS_INDEX 0x70
#define CMOS_DATA 0x71
#define CMOS_STATUS_A 0x0a
#define CMOS_STATUS_B 0x0b

static uint8_t cmos_read(uint8_t index) {
    outb(CMOS_INDEX, index);
    return inb(CMOS_DATA);
}

static unsigned from_bcd(uint8_t value) {
    return (value & 0x0f) + (value >> 4) * 10;
}

static int plausible(const RTC_Time *time) {
    if (time->year < 1970 || time->year > 2199)
        return 0;
    if (time->month < 1 || time->month > 12)
        return 0;
    if (time->day < 1 || time->day > rtc_days_in_month(time->year, time->month))
        return 0;
    return time->hour < 24 && time->minute < 60 && time->second < 60;
}

int rtc_read(RTC_Time *out) {
    if (!out)
        return -1;
    uint8_t status = cmos_read(CMOS_STATUS_B);
    uint8_t second = 0, minute = 0, hour = 0, day = 0, month = 0, year = 0;
    int stable = 0;
    for (int attempt = 0; attempt < 4; attempt++) {
        int wait = 100000;
        while ((cmos_read(CMOS_STATUS_A) & 0x80) && --wait)
            ;
        if (!wait)
            return -1;
        second = cmos_read(0x00);
        minute = cmos_read(0x02);
        hour = cmos_read(0x04);
        day = cmos_read(0x07);
        month = cmos_read(0x08);
        year = cmos_read(0x09);
        if (second == cmos_read(0x00) && !(cmos_read(CMOS_STATUS_A) & 0x80)) {
            stable = 1;
            break;
        }
    }
    if (!stable)
        return -1;

    int pm = hour & 0x80;
    hour &= 0x7f;
    if (!(status & 0x04)) {
        second = (uint8_t)from_bcd(second);
        minute = (uint8_t)from_bcd(minute);
        hour = (uint8_t)from_bcd(hour);
        day = (uint8_t)from_bcd(day);
        month = (uint8_t)from_bcd(month);
        year = (uint8_t)from_bcd(year);
    }
    if (!(status & 0x02)) {
        hour %= 12;
        if (pm)
            hour += 12;
    }

    RTC_Time time = {
        .year = year < 70 ? 2000u + year : 1900u + year,
        .month = month,
        .day = day,
        .hour = hour,
        .minute = minute,
        .second = second,
    };
    if (!plausible(&time))
        return -1;
    *out = time;
    return 0;
}
