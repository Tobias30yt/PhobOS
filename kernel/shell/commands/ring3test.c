#include "console.h"
#include "userspace.h"
void command_ring3test(char *args) {
    (void)args;
    console_writeln(userspace_test() == 0 ? "Ring 3 SYSCALL/SYSRET round trip: PASS"
                                          : "Ring 3 SYSCALL/SYSRET round trip: FAIL / unavailable");
}
