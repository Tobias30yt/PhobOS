#ifndef ELF_APP_H
#define ELF_APP_H
#include <stdint.h>
/* Trusted kernel applications only. ABI v2 appends a numbered service gate. */
enum {
    PH_SYS_WRITE = 1,
    PH_SYS_UPTIME = 2,
    PH_SYS_OPEN = 3,
    PH_SYS_READ = 4,
    PH_SYS_CLOSE = 5,
    PH_SYS_SEEK = 6
};
typedef struct {
    uint64_t version;
    void (*putchar)(char);
    void (*puts)(const char *);
    int64_t (*service)(uint64_t, uint64_t, uint64_t, uint64_t);
} PhElfAPI;
#endif
