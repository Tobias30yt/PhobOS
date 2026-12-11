#include "console.h"
#include "userspace.h"
void command_proctest(char *args) {
    const char *arg = *args ? args : "PhobOS";
    unsigned pid;
    int status;
    if (userspace_process(arg, &pid, &status)) {
        console_writeln("Process unavailable");
        return;
    }
    console_write("PID: ");
    console_write_uint(pid);
    console_putchar('\n');
    console_write("Exit: ");
    console_write_uint((unsigned)status);
    console_putchar('\n');
    console_writeln(status == (unsigned char)arg[0] ? "Process argv test: PASS"
                                                    : "Process argv test: FAIL");
}
