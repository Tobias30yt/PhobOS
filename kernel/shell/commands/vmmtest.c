#include "vmm.h"
#include "console.h"
void command_vmmtest(char *args) {
    (void)args;
    console_writeln(vmm_test() == 0 ? "Virtual page alias: PASS"
                                    : "Virtual page alias: FAIL / unavailable");
}
