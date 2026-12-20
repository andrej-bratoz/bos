#include <bos.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "internal.h"

/* Public functions lock the file; the *_unlocked ones expect that it is. A whole
   printf is one unit, so the output of different threads doesn't get mixed. */
typedef enum {
    READING,        /* the buffer holds data from the file */
    WRITING,        /* the buffer holds data for the file */
    DIRECT          /* writing without a buffer */
} Mode;

struct FILE {
    mutex_t lock;
    int    fd;
    Mode   mode;
    FILE*  next;                /* in open_files */
    int    at_end, failed;
    size_t position, length;    /* READING: unread part of the buffer. WRITING: length bytes wait */
    unsigned char buffer[512];
};

static FILE standard[3] = { { .fd = 0 }, { .fd = 1, .mode = DIRECT }, { .fd = 2, .mode = DIRECT } };
FILE* const stdin  = &standard[0];
FILE* const stdout = &standard[1];
FILE* const stderr = &standard[2];

/* From fopen, not yet closed. Take this lock before that of a file. */
static FILE*   open_files;
static mutex_t open_files_lock = MUTEX_INIT;

static size_t fwrite_unlocked(const void* data, size_t size, size_t count, FILE* f);

/* ---- printf --------------------------------------------------------------- */

/* Where formatted text goes: a string, or a file through a small buffer. */
typedef struct {
    char*  out;
    size_t size;
    size_t used;
    FILE*  file;        /* NULL = string: text that doesn't fit is dropped */
    size_t total;
} Sink;

static void sink_flush(Sink* s) {
    fwrite_unlocked(s->out, 1, s->used, s->file);
    s->used = 0;
}

static void put(Sink* s, char c) {
    s->total++;
    if (s->file && s->used == s->size)
        sink_flush(s);
    if (s->used < s->size)
        s->out[s->used++] = c;
}

static void pad(Sink* s, char c, int count) {
    while (count-- > 0)
        put(s, c);
}

typedef struct {
    int left, zero, plus;
    int width;
    int precision;      /* -1 = not given */
} Spec;

/* prefix + digits, padded to the width */
static void put_number(Sink* s, const Spec* f, const char* prefix, const char* digits, int length, int zero) {
    int prefix_length = (int)strlen(prefix);
    int fill = f->width - prefix_length - length;
    if (!f->left && !zero)
        pad(s, ' ', fill);
    while (*prefix)
        put(s, *prefix++);
    if (!f->left && zero)
        pad(s, '0', fill);
    for (int i = 0; i < length; i++)
        put(s, digits[i]);
    if (f->left)
        pad(s, ' ', fill);
}

static void put_integer(Sink* s, const Spec* f, const char* prefix, uint64_t v, unsigned base, int upper) {
    const char* set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char text[64];
    char* p = text + sizeof(text);
    int minimum = f->precision < 0 ? 1 : f->precision > 60 ? 60 : f->precision;
    while (v || text + sizeof(text) - p < minimum) {
        *--p = set[v % base];
        v /= base;
    }
    put_number(s, f, prefix, p, (int)(text + sizeof(text) - p), f->zero && f->precision < 0);
}

static void put_double(Sink* s, const Spec* f, double v) {
    const char* prefix = __builtin_signbit(v) ? "-" : f->plus ? "+" : "";
    if (__builtin_isnan(v)) {
        put_number(s, f, "", "nan", 3, 0);
        return;
    }
    v = __builtin_fabs(v);
    int precision = f->precision < 0 ? 6 : f->precision > 15 ? 15 : f->precision;
    double scale = 1;
    for (int i = 0; i < precision; i++)
        scale *= 10;
    if (v >= 1.8e19) {          /* the integer part must fit 64 bits; no %e to fall back to */
        put_number(s, f, prefix, __builtin_isinf(v) ? "inf" : "(huge)", __builtin_isinf(v) ? 3 : 6, 0);
        return;
    }
    uint64_t whole = (uint64_t)v;
    uint64_t fraction = (uint64_t)((v - (double)whole) * scale + 0.5);
    if (fraction >= (uint64_t)scale) {      /* 0.9999999 rounds up to 1 */
        whole++;
        fraction = 0;
    }
    char text[48];
    char* p = text + sizeof(text);
    for (int i = 0; i < precision; i++, fraction /= 10)
        *--p = '0' + fraction % 10;
    if (precision)
        *--p = '.';
    do *--p = '0' + whole % 10; while (whole /= 10);
    put_number(s, f, prefix, p, (int)(text + sizeof(text) - p), f->zero);
}

static void format_to(Sink* s, const char* p, va_list args) {
    for (; *p; p++) {
        if (*p != '%') {
            put(s, *p);
            continue;
        }
        const char* start = p++;
        Spec f = { 0, 0, 0, 0, -1 };
        for (;; p++) {
            if (*p == '-')      f.left = 1;
            else if (*p == '0') f.zero = 1;
            else if (*p == '+') f.plus = 1;
            else break;
        }
        if (*p == '*') {
            f.width = va_arg(args, int);
            if (f.width < 0) { f.left = 1; f.width = -f.width; }
            p++;
        } else {
            while (*p >= '0' && *p <= '9')
                f.width = f.width * 10 + (*p++ - '0');
        }
        if (*p == '.') {
            p++;
            f.precision = 0;
            if (*p == '*') {
                f.precision = va_arg(args, int);
                p++;
            } else {
                while (*p >= '0' && *p <= '9')
                    f.precision = f.precision * 10 + (*p++ - '0');
            }
        }
        int is_long = 0;
        for (; *p == 'l' || *p == 'z' || *p == 'h'; p++)
            is_long |= *p != 'h';

        switch (*p) {
        case 'd':
        case 'i': {
            long v = is_long ? va_arg(args, long) : va_arg(args, int);
            put_integer(s, &f, v < 0 ? "-" : f.plus ? "+" : "", v < 0 ? -(uint64_t)v : (uint64_t)v, 10, 0);
            break;
        }
        case 'u':
        case 'x':
        case 'X':
        case 'o': {
            uint64_t v = is_long ? va_arg(args, unsigned long) : va_arg(args, unsigned);
            put_integer(s, &f, "", v, *p == 'u' ? 10 : *p == 'o' ? 8 : 16, *p == 'X');
            break;
        }
        case 'p':
            put_integer(s, &f, "0x", (uint64_t)va_arg(args, void*), 16, 0);
            break;
        case 'f':
            put_double(s, &f, va_arg(args, double));
            break;
        case 'c': {
            char c = (char)va_arg(args, int);
            put_number(s, &f, "", &c, 1, 0);
            break;
        }
        case 's': {
            const char* text = va_arg(args, const char*);
            if (!text)
                text = "(null)";
            int length = 0;
            while ((f.precision < 0 || length < f.precision) && text[length])
                length++;
            put_number(s, &f, "", text, length, 0);
            break;
        }
        case '%':
            put(s, '%');
            break;
        default:        /* unknown: show it as written */
            while (start < p)
                put(s, *start++);
            if (!*p)
                return;
            put(s, *p);
        }
    }
}

int vfprintf(FILE* f, const char* format, va_list args) {
    char buffer[256];
    Sink s = { buffer, sizeof(buffer), 0, f, 0 };
    mutex_lock(&f->lock);
    format_to(&s, format, args);
    sink_flush(&s);
    int failed = f->failed;
    mutex_unlock(&f->lock);
    return failed ? -1 : (int)s.total;
}

int vsnprintf(char* out, size_t size, const char* format, va_list args) {
    Sink s = { out, size ? size - 1 : 0, 0, NULL, 0 };
    format_to(&s, format, args);
    if (size)
        out[s.used] = '\0';
    return (int)s.total;
}

int vprintf(const char* format, va_list args) { return vfprintf(stdout, format, args); }

int printf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    int n = vfprintf(stdout, format, args);
    va_end(args);
    return n;
}

int fprintf(FILE* f, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int n = vfprintf(f, format, args);
    va_end(args);
    return n;
}

int snprintf(char* out, size_t size, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int n = vsnprintf(out, size, format, args);
    va_end(args);
    return n;
}

/* ---- writing -------------------------------------------------------------- */

/* Returns how much was written; less than size only after an error. */
static size_t write_all(FILE* f, const void* data, size_t size) {
    size_t done = 0;
    while (done < size) {
        ssize_t n = write(f->fd, (const char*)data + done, size - done);
        if (n <= 0) {
            f->failed = 1;
            break;
        }
        done += (size_t)n;
    }
    return done;
}

static int flush_unlocked(FILE* f) {
    if (f->mode != WRITING || f->length == 0)
        return 0;
    size_t length = f->length;
    f->length = 0;              /* after an error too: trying again would write parts twice */
    return write_all(f, f->buffer, length) == length ? 0 : EOF;
}

static size_t fwrite_unlocked(const void* data, size_t size, size_t count, FILE* f) {
    size_t total = size * count;
    if (f->mode == READING) {
        errno = EBADF;
        f->failed = 1;
        return 0;
    }
    if (f->mode == WRITING && total > sizeof(f->buffer) - f->length && flush_unlocked(f) != 0)
        return 0;
    if (f->mode == WRITING && total <= sizeof(f->buffer)) {
        memcpy(f->buffer + f->length, data, total);
        f->length += total;
        return size ? count : 0;
    }
    return size ? write_all(f, data, total) / size : 0;
}

size_t fwrite(const void* data, size_t size, size_t count, FILE* f) {
    mutex_lock(&f->lock);
    size_t n = fwrite_unlocked(data, size, count, f);
    mutex_unlock(&f->lock);
    return n;
}

int fputc(int c, FILE* f) {
    unsigned char byte = (unsigned char)c;
    return fwrite(&byte, 1, 1, f) == 1 ? byte : EOF;
}

int fputs(const char* s, FILE* f) {
    size_t n = strlen(s);
    return fwrite(s, 1, n, f) == n ? 0 : EOF;
}

int putchar(int c)      { return fputc(c, stdout); }
int puts(const char* s) { return printf("%s\n", s); }

void perror(const char* what) { fprintf(stderr, "%s: %s\n", what, strerror(errno)); }

/* ---- files and reading -------------------------------------------------------------- */

static int parse_mode(const char* mode) {
    int flags;
    switch (*mode++) {
    case 'r': flags = O_RDONLY; break;
    case 'w': flags = O_WRONLY | O_CREAT | O_TRUNC; break;
    case 'a': flags = O_WRONLY | O_CREAT | O_APPEND; break;
    default:  return -1;
    }
    for (; *mode; mode++) {
        if (*mode == 'x' && (flags & O_TRUNC))
            flags |= O_EXCL;
        else if (*mode != 'b')
            return -1;
    }
    return flags;
}

FILE* fopen(const char* path, const char* mode) {
    int flags = parse_mode(mode);
    if (flags < 0) {
        errno = EINVAL;
        return NULL;
    }
    FILE* f = calloc(1, sizeof(FILE));      /* first: open() may empty the file */
    if (!f)
        return NULL;
    f->fd = open(path, flags);
    if (f->fd < 0) {
        free(f);
        return NULL;
    }
    f->mode = flags & O_WRONLY ? WRITING : READING;
    mutex_lock(&open_files_lock);
    f->next = open_files;
    open_files = f;
    mutex_unlock(&open_files_lock);
    return f;
}

int fclose(FILE* f) {
    mutex_lock(&open_files_lock);
    for (FILE** link = &open_files; *link; link = &(*link)->next) {
        if (*link == f) {
            *link = f->next;
            break;
        }
    }
    mutex_unlock(&open_files_lock);
    int failed = fflush(f) != 0;
    failed |= close(f->fd) != 0;
    if (f < standard || f >= standard + 3)
        free(f);
    return failed ? EOF : 0;
}

int fflush(FILE* f) {
    int result = 0;
    if (f) {
        mutex_lock(&f->lock);
        result = flush_unlocked(f);
        mutex_unlock(&f->lock);
        return result;
    }
    mutex_lock(&open_files_lock);
    for (f = open_files; f; f = f->next)
        if (fflush(f) != 0)
            result = EOF;
    mutex_unlock(&open_files_lock);
    return result;
}

/* The kernel closes the files themselves. */
void __flush_files(void) { fflush(NULL); }

static int fgetc_unlocked(FILE* f) {
    if (f->mode != READING) {
        errno = EBADF;
        f->failed = 1;
        return EOF;
    }
    if (f->position == f->length) {
        ssize_t n = read(f->fd, f->buffer, sizeof(f->buffer));
        if (n <= 0) {
            if (n < 0) f->failed = 1;
            else       f->at_end = 1;
            return EOF;
        }
        f->position = 0;
        f->length = (size_t)n;
    }
    return f->buffer[f->position++];
}

int fgetc(FILE* f) {
    mutex_lock(&f->lock);
    int c = fgetc_unlocked(f);
    mutex_unlock(&f->lock);
    return c;
}

int getchar(void) { return fgetc(stdin); }

char* fgets(char* out, int size, FILE* f) {
    int n = 0;
    mutex_lock(&f->lock);
    while (n + 1 < size) {
        int c = fgetc_unlocked(f);
        if (c == EOF)
            break;
        out[n++] = (char)c;
        if (c == '\n')
            break;
    }
    mutex_unlock(&f->lock);
    if (n == 0)
        return NULL;
    out[n] = '\0';
    return out;
}

size_t fread(void* out, size_t size, size_t count, FILE* f) {
    size_t total = size * count, done = 0;
    mutex_lock(&f->lock);
    while (done < total) {
        int c = fgetc_unlocked(f);
        if (c == EOF)
            break;
        ((unsigned char*)out)[done++] = (unsigned char)c;
    }
    mutex_unlock(&f->lock);
    return size ? done / size : 0;
}

int feof(FILE* f)   { return f->at_end; }
int ferror(FILE* f) { return f->failed; }
