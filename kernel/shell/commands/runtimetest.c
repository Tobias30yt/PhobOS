#include "console.h"
#include "ph_convert.h"
#include "ph_posix.h"
#include <limits.h>
void command_runtimetest(char *args) {
    (void)args;
    unsigned char *p = ph_calloc(8, 1);
    int ok = p && p[0] == 0 && p[7] == 0;
    if (p) {
        p[0] = 42;
        unsigned char *q = ph_realloc(p, 32);
        ok = ok && q && q[0] == 42;
        ph_free(q ? q : p);
    }
    console_writeln(ok ? "Heap: PASS" : "Heap: FAIL");
    console_writeln(ph_sqrt(81) == 9 && ph_isdigit('5') && ph_tolower('A') == 'a'
                        ? "Math/ctype: PASS"
                        : "Math/ctype: FAIL");
    PH_FILE *f = ph_fopen("CONSOLE.TTF", "rb");
    unsigned char b[4];
    ok = 0;
    if (f) {
        ok = ph_fread(b, 1, 4, f) == 4 && ph_ftell(f) == 4 && ph_fseek(f, 0, 0) == 0 &&
             ph_ftell(f) == 0;
        ph_fclose(f);
    }
    console_writeln(ok ? "File read/seek: PASS" : "File read/seek: FAIL");
    ph_stat_t st;
    char cwd[2];
    int64_t sec;
    long ns;
    ok = ph_stat("CONSOLE.TTF", &st) == 0 && st.size > 0 && (st.mode & PH_S_IFREG) &&
         ph_getcwd(cwd, sizeof cwd) && cwd[0] == '/' && ph_clock_gettime(&sec, &ns) == 0 &&
         ns >= 0 && ns < 1000000000;
    console_writeln(ok ? "POSIX subset: PASS" : "POSIX subset: FAIL");
    char *copy = ph_strdup("PhobOS");
    ok = copy && ph_strnlen(copy, 3) == 3 && !ph_strcmp(copy, "PhobOS");
    if (copy)
        ph_free(copy);
    console_writeln(ok && ph_floor(-1.25) == -2 && ph_ceil(1.25) == 2 && ph_trunc(-1.25) == -1 &&
                            ph_fabs(-2) == 2
                        ? "libc/libm subset: PASS"
                        : "libc/libm subset: FAIL");
    char *end;
    ph_errno = 0;
    ok = ph_strtol(" -0x2a!", &end, 0) == -42 && *end == '!' && ph_strtoul("077", &end, 0) == 63 &&
         !*end;
    ok = ok && ph_strtol("99999999999999999999999999", &end, 10) == LONG_MAX && ph_errno == 34;
    console_writeln(ok && ph_isxdigit('F') && ph_toupper('a') == 'A' ? "Integer conversion: PASS"
                                                                     : "Integer conversion: FAIL");
}
/* A socket handle can be reused; its generation number keeps the receipts. */
