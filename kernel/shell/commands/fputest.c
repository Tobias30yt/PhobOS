#include "console.h"
#include "shell_commands.h"
#include "timer.h"

void command_fputest(char *args) {
    (void)args;
    volatile double a = 1.5, b = 2.25;
    double result = a * b;
    double x87;
    __asm__ volatile("fldl %1; fmull %2; fstpl %0" : "=m"(x87) : "m"(a), "m"(b) : "st");
    console_writeln(result == 3.375 ? "SSE2 arithmetic: PASS" : "SSE2 arithmetic: FAIL");
    console_writeln(x87 == 3.375 ? "x87 arithmetic: PASS" : "x87 arithmetic: FAIL");
    double preserved;
    double expected = 42.125;
    /* Wait for interrupts while XMM0 holds a known value. */
    __asm__ volatile("movsd %1, %%xmm0; hlt; movsd %%xmm0, %0"
                     : "=m"(preserved)
                     : "m"(expected)
                     : "xmm0", "memory");
    console_writeln(preserved == expected ? "IRQ XMM preservation: PASS"
                                          : "IRQ XMM preservation: FAIL");
}
/* The image parser is strict because image files are enthusiastic liars. */
