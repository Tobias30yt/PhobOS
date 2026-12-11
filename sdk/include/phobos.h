#ifndef PHOBOS_SDK_H
#define PHOBOS_SDK_H
#include <stdint.h>
#define GD_ABI 1
#define GD_CALL __attribute__((ms_abi))
typedef struct {
    uint32_t version;
    void(GD_CALL *line)(const char *text);
    void(GD_CALL *files)(void);
    void(GD_CALL *system)(void);
    void(GD_CALL *terminal)(void);
    void(GD_CALL *disks)(void);
} GD_API;
#endif
/* The upper half is intentional; "simplify" is not a paging plan. */
