#ifndef PH_SDK_STDIO_H
#define PH_SDK_STDIO_H
#include <stdarg.h>
#include <stddef.h>
typedef struct PH_FILE FILE;
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define BUFSIZ 4096
extern FILE *stdin, *stdout, *stderr;
FILE *fopen(const char *, const char *);
FILE *fdopen(int, const char *);
int fclose(FILE *);
size_t fread(void *, size_t, size_t, FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
int fseek(FILE *, long, int);
long ftell(FILE *);
int feof(FILE *), ferror(FILE *), fflush(FILE *);
int fgetc(FILE *), getchar(void), fputc(int, FILE *), putchar(int), puts(const char *),
    fputs(const char *, FILE *);
int printf(const char *, ...), fprintf(FILE *, const char *, ...),
    vfprintf(FILE *, const char *, va_list);
int fileno(FILE *);
int rename(const char *, const char *);
int getc(FILE *);
int ungetc(int, FILE *);
void rewind(FILE *);
void clearerr(FILE *);
char *fgets(char *, int, FILE *);
int snprintf(char *, size_t, const char *, ...);
int vsnprintf(char *, size_t, const char *, va_list);
int sprintf(char *, const char *, ...);
int vsprintf(char *, const char *, va_list);
void setbuf(FILE *, char *);
#endif
