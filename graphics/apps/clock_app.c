#include "clock_app.h"
#include "keyboard.h"
#include "rtc.h"
#include "timer.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static unsigned display_year, display_month;
static int have_today, dirty;
static uint32_t last_tick;
enum { CLOCK_CALENDAR, CLOCK_STOPWATCH, CLOCK_TIMER };
static int mode, running, timer_finished;
static uint32_t stopwatch_started, stopwatch_elapsed, timer_deadline, timer_remaining;
static unsigned timer_input, timer_digits, lap_count;
static uint32_t laps[8];

static void format_duration(char *out, size_t capacity, uint32_t milliseconds, int tenths) {
    uint32_t seconds = milliseconds / 1000;
    if (tenths)
        snprintf(out, capacity, "%02u:%02u.%u", seconds / 60, seconds % 60,
                 (milliseconds / 100) % 10);
    else
        snprintf(out, capacity, "%02u:%02u:%02u", seconds / 3600,
                 (seconds / 60) % 60, seconds % 60);
}
static uint32_t stopwatch_value(uint32_t now) {
    return stopwatch_elapsed + (running && mode == CLOCK_STOPWATCH ? now - stopwatch_started : 0);
}
static uint32_t timer_value(uint32_t now) {
    if (running && mode == CLOCK_TIMER) {
        uint32_t remaining = timer_deadline - now;
        return (int32_t)remaining > 0 ? remaining : 0;
    }
    return timer_remaining;
}

static void add_line(GD_Output *out, const char *text) {
    if (out->count >= GD_LINES)
        return;
    unsigned i = 0;
    while (text[i] && i < GD_COLUMNS - 1) {
        out->lines[out->count][i] = text[i];
        i++;
    }
    out->lines[out->count][i] = 0;
    out->count++;
}

static void remember_today(const RTC_Time *now) {
    have_today = 1;
    if (!display_year) {
        display_year = now->year;
        display_month = now->month;
    }
}

static void ensure_display(void) {
    if (display_year)
        return;
    RTC_Time now;
    if (!rtc_read(&now)) {
        display_year = now.year;
        display_month = now.month;
    } else {
        display_year = 2000;
        display_month = 1;
    }
}

void clock_init(void) {
    display_year = display_month = 0;
    have_today = 0;
    dirty = 1;
    last_tick = 0;
    mode = CLOCK_CALENDAR;
    running = timer_finished = 0;
    stopwatch_started = stopwatch_elapsed = timer_deadline = timer_remaining = 0;
    timer_input = timer_digits = lap_count = 0;
}

int clock_key(unsigned key) {
    uint32_t now = timer_get_ticks();
    if (key == '\t') {
        if (running && mode == CLOCK_STOPWATCH) stopwatch_elapsed += now - stopwatch_started;
        if (running && mode == CLOCK_TIMER) timer_remaining = timer_value(now);
        mode = (mode + 1) % 3;
        running = 0;
        dirty = 1;
        return 1;
    }
    if (mode == CLOCK_STOPWATCH) {
        if (key == 's' || key == 'S' || key == '\n' || key == '\r') {
            if (running) { stopwatch_elapsed += now - stopwatch_started; running = 0; }
            else { stopwatch_started = now; running = 1; }
        } else if (key == 'l' || key == 'L') {
            if (lap_count == 8) { memmove(laps, laps + 1, 7 * sizeof(laps[0])); lap_count--; }
            laps[lap_count++] = stopwatch_value(now);
        } else if (key == 'r' || key == 'R') {
            running = 0; stopwatch_started = stopwatch_elapsed = lap_count = 0;
        } else if (key != KEY_LEFT && key != KEY_RIGHT && key != KEY_UP && key != KEY_DOWN) return 0;
        dirty = 1;
        return 1;
    }
    if (mode == CLOCK_TIMER) {
        if (key >= '0' && key <= '9' && !running && timer_digits < 6) {
            timer_input = timer_input * 10 + key - '0';
            timer_digits++;
            timer_finished = 0;
        } else if (key == 8 && timer_digits && !running) {
            timer_input /= 10; timer_digits--;
        } else if (key == 'r' || key == 'R') {
            running = timer_finished = 0; timer_input = timer_digits = timer_remaining = 0;
        } else if (key == 's' || key == 'S' || key == '\n' || key == '\r') {
            if (running) {
                timer_remaining = timer_value(now); running = 0;
            } else if (timer_remaining || timer_input) {
                uint32_t remaining = timer_remaining ? timer_remaining : timer_input * 1000;
                timer_deadline = now + remaining;
                timer_remaining = remaining;
                timer_input = timer_digits = 0;
                timer_finished = 0;
                running = remaining != 0;
            }
        } else if (key != KEY_LEFT && key != KEY_RIGHT && key != KEY_UP && key != KEY_DOWN) return 0;
        dirty = 1;
        return 1;
    }
    ensure_display();
    if (key == KEY_LEFT) {
        if (display_month == 1) {
            if (display_year > 1970) {
                display_year--;
                display_month = 12;
            }
        } else {
            display_month--;
        }
        dirty = 1;
        return 1;
    }
    if (key == KEY_RIGHT) {
        if (display_month == 12) {
            if (display_year < 2199) {
                display_year++;
                display_month = 1;
            }
        } else {
            display_month++;
        }
        dirty = 1;
        return 1;
    }
    if (key == KEY_UP) {
        if (display_year > 1970)
            display_year--;
        dirty = 1;
        return 1;
    }
    if (key == KEY_DOWN) {
        if (display_year < 2199)
            display_year++;
        dirty = 1;
        return 1;
    }
    if (key == 't' || key == 'T' || key == KEY_HOME) {
        RTC_Time now;
        if (!rtc_read(&now)) {
            remember_today(&now);
            display_year = now.year;
            display_month = now.month;
        }
        dirty = 1;
        return 1;
    }
    if (key == 'r' || key == 'R') {
        dirty = 1;
        return 1;
    }
    return 0;
}

int clock_poll(GD_Output *out, int force) {
    uint32_t ticks = timer_get_ticks();
    if (running && mode == CLOCK_TIMER && (int32_t)(timer_deadline - ticks) <= 0) {
        timer_remaining = 0; running = 0; timer_finished = 1; dirty = 1;
    }
    if (mode != CLOCK_CALENDAR && running && ticks - last_tick >= 100) dirty = 1;
    if (!force && !dirty && ticks - last_tick < 1000)
        return 0;
    last_tick = ticks;
    dirty = 0;
    if (!out)
        return 0;

    out->count = 0;
    if (mode == CLOCK_STOPWATCH) {
        char duration[32], line[GD_COLUMNS];
        add_line(out, "Clock | Stopwatch");
        add_line(out, "");
        format_duration(duration, sizeof(duration), stopwatch_value(ticks), 1);
        snprintf(line, sizeof(line), "%s%s", duration, running ? "  RUNNING" : "  PAUSED");
        add_line(out, line);
        add_line(out, "");
        add_line(out, "S / Enter: start or pause | L: lap | R: reset");
        add_line(out, "Tab: Calendar / Stopwatch / Timer");
        add_line(out, "");
        for (unsigned i = 0; i < lap_count; i++) {
            format_duration(duration, sizeof(duration), laps[i], 1);
            snprintf(line, sizeof(line), "Lap %u   %s", i + 1, duration);
            add_line(out, line);
        }
        return 1;
    }
    if (mode == CLOCK_TIMER) {
        char duration[32], line[GD_COLUMNS];
        add_line(out, "Clock | Countdown Timer");
        add_line(out, "");
        if (timer_finished) add_line(out, "TIME IS UP!");
        else if (timer_input) {
            snprintf(line, sizeof(line), "Set duration: %u second%s", timer_input,
                     timer_input == 1 ? "" : "s");
            add_line(out, line);
        } else {
            format_duration(duration, sizeof(duration), timer_value(ticks), 0);
            snprintf(line, sizeof(line), "%s%s", duration, running ? "  RUNNING" : "  PAUSED");
            add_line(out, line);
        }
        add_line(out, "");
        add_line(out, "Type seconds (1-999999) | S / Enter: start or pause");
        add_line(out, "R: reset | Backspace: edit | Tab: switch mode");
        return 1;
    }
    add_line(out, "Clock | Calendar");
    add_line(out, "Tab: Calendar / Stopwatch / Timer");
    RTC_Time now = {0};
    int live = !rtc_read(&now);
    if (live)
        remember_today(&now);
    else if (!have_today) {
        add_line(out, "Clock");
        add_line(out, "");
        add_line(out, "The real-time clock could not be read.");
        add_line(out, "Check the CMOS battery and firmware settings.");
        return 1;
    }

    ensure_display();
    if (!live) {
        add_line(out, "Clock");
        add_line(out, "");
        add_line(out, "The real-time clock is temporarily unavailable.");
        add_line(out, "The calendar below shows the last known month.");
        add_line(out, "");
    }

    char text[GD_COLUMNS];
    if (live) {
        snprintf(text, sizeof(text), "%s, %u %s %u",
                 rtc_weekday_name(rtc_weekday(now.year, now.month, now.day)), now.day,
                 rtc_month_name(now.month), now.year);
        add_line(out, text);
        snprintf(text, sizeof(text), "%02u:%02u:%02u  |  Day %u of %u", now.hour, now.minute,
                 now.second, rtc_day_of_year(now.year, now.month, now.day),
                 rtc_is_leap(now.year) ? 366u : 365u);
        add_line(out, text);
        add_line(out, "");
    }

    int viewing_today = live && display_year == now.year && display_month == now.month;
    snprintf(text, sizeof(text), "%s %u%s", rtc_month_name(display_month), display_year,
             viewing_today ? "  (current month)" : "");
    add_line(out, text);
    add_line(out, " Mo  Tu  We  Th  Fr  Sa  Su");

    unsigned first = (rtc_weekday(display_year, display_month, 1) + 6) % 7;
    unsigned days = rtc_days_in_month(display_year, display_month);
    unsigned weeks = (first + days + 6) / 7;
    unsigned day = 1;
    for (unsigned week = 0; week < weeks; week++) {
        char line[GD_COLUMNS];
        unsigned length = 0;
        for (unsigned slot = 0; slot < 7; slot++) {
            char cell[5] = "    ";
            if ((week || slot >= first) && day <= days) {
                cell[1] = viewing_today && day == now.day ? '*' : ' ';
                cell[2] = day < 10 ? ' ' : (char)('0' + day / 10);
                cell[3] = (char)('0' + day % 10);
                day++;
            }
            memcpy(line + length, cell, 4);
            length += 4;
        }
        line[length] = 0;
        add_line(out, line);
    }

    add_line(out, "");
    add_line(out, "Left/Right: month | Up/Down: year");
    add_line(out, "T: today | R: refresh | * marks today");
    add_line(out, "Source: CMOS real-time clock, local time without time-zone conversion.");
    return 1;
}
