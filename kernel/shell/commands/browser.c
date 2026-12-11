#include "browser.h"
#include "console.h"
#include "gui.h"
#include "window.h"
void command_browser(char *args) {
    browser_init();
    if (args && *args)
        browser_navigate(args);
    if (console_is_redirected()) {
        window_open(5);
        return;
    }
    gui_run_app(5);
    console_clear();
    console_writeln("Returned to PhobOS Shell.");
}
