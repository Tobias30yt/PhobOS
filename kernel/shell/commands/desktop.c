#include "console.h"
#include "gui.h"
#include "shell_commands.h"
void command_desktop(char *args) {
    (void)args;
    if (console_is_redirected()) {
        console_writeln("Desktop is already running.");
        return;
    }
    gui_run();
    console_clear();
    console_writeln("Returned to PhobOS Shell.");
}
/* One channel at a time; the colors asked for personal space. */
