#ifndef PH_LIBC_H
#define PH_LIBC_H
#include "native_runtime.h"
typedef struct PH_FILE PH_FILE;
PH_FILE *ph_fopen(const char *path, const char *mode);
PH_FILE *ph_fdopen(int fd, const char *mode);
int ph_fclose(PH_FILE *f);
size_t ph_fread(void *p, size_t size, size_t count, PH_FILE *f);
size_t ph_fwrite(const void *p, size_t size, size_t count, PH_FILE *f);
int ph_fseek(PH_FILE *f, int64_t off, int whence);
int64_t ph_ftell(PH_FILE *f);
int ph_feof(PH_FILE *f);
int ph_ferror(PH_FILE *f);
int ph_fileno(PH_FILE *f);
int ph_ungetc(int c, PH_FILE *f);
void ph_clearerr(PH_FILE *f);
int ph_strcmp(const char *a, const char *b);
int ph_isdigit(int c);
int ph_isalpha(int c);
int ph_isspace(int c);
int ph_tolower(int c);
double ph_sqrt(double x);
void ph_sleep_ms(uint32_t ms);
#endif
/* This buffer wraps. The packet does not care about our feelings. */
