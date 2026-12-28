#pragma once
#include <stdarg.h>
#include <stddef.h>

#define EOF (-1)

#ifdef __cplusplus
extern "C" {
#endif

/* Reading is buffered, and so is writing to files: fclose, fflush and the end of the
   program write out the rest. What goes to stdout and stderr appears immediately. */
typedef struct FILE FILE;
extern FILE* const stdin;
extern FILE* const stdout;
extern FILE* const stderr;

/* %d %i %u %x %X %o %c %s %p %f %%, with width, precision, '-', '0', '+',
   '*' and the length modifiers h, l, ll, z. */
int printf(const char* format, ...) __attribute__((format(printf, 1, 2)));
int fprintf(FILE* f, const char* format, ...) __attribute__((format(printf, 2, 3)));
int snprintf(char* out, size_t size, const char* format, ...) __attribute__((format(printf, 3, 4)));
int vprintf(const char* format, va_list args);
int vfprintf(FILE* f, const char* format, va_list args);
int vsnprintf(char* out, size_t size, const char* format, va_list args);

int putchar(int c);
int puts(const char* s);
int fputc(int c, FILE* f);
int fputs(const char* s, FILE* f);
size_t fwrite(const void* data, size_t size, size_t count, FILE* f);

/* mode: "r" = read, "w" = write a new file or replace the old one, "a" = write at the
   end. With "x" after "w", an existing file is an error. No "+" yet; "b" changes nothing. */
FILE*  fopen(const char* path, const char* mode);
int    fclose(FILE* f);         /* check the result after writing: the disk may be full */
int    fflush(FILE* f);         /* NULL = all files */
int    remove(const char* path);                    /* a file or an empty directory */
int    rename(const char* from, const char* to);    /* also into another folder; a file replaces a file */
int    getchar(void);
int    fgetc(FILE* f);
char*  fgets(char* out, int size, FILE* f);         /* keeps the '\n' */
size_t fread(void* out, size_t size, size_t count, FILE* f);
int    feof(FILE* f);
int    ferror(FILE* f);

void perror(const char* what);

#ifdef __cplusplus
}
#endif
