#include "calculator.h"
#include "console.h"
#include "desktop_apps.h"
#include "gui.h"
#include "rtc.h"
#include "window.h"
#include <stdio.h>
static void open_app(int app) {
    if (console_is_redirected()) { window_open(app); return; }
    gui_run_app(app);
    console_clear();
    console_writeln("Returned to PhobOS Shell.");
}
void command_calculator(char *args) {
    if (args && *args) {
        char output[96];
        double value;
        if (!calculator_evaluate(args, 0, &value, output)) calculator_format(value, output);
        console_writeln(output);
    } else open_app(APP_CALCULATOR);
}
void command_monitor(char *args) { (void)args; open_app(APP_MONITOR); }

void command_date(char *args) {
    (void)args;
    RTC_Time now;
    if (rtc_read(&now)) {
        console_writeln("Real-time clock unavailable.");
        return;
    }
    char text[96];
    snprintf(text, sizeof(text), "%s, %u %s %u  %02u:%02u:%02u",
             rtc_weekday_name(rtc_weekday(now.year, now.month, now.day)), now.day,
             rtc_month_name(now.month), now.year, now.hour, now.minute, now.second);
    console_writeln(text);
}

void command_clock(char *args) {
    (void)args;
    if (console_is_redirected()) {
        command_date(args);
        return;
    }
    open_app(APP_CLOCK);
}
