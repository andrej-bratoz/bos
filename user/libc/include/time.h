/* All times are local time: the PC's clock doesn't say which time zone it is in. So
   time() counts seconds since 1970-01-01 00:00 local time, and gmtime() = localtime(). */
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int64_t time_t;

struct tm {
    int tm_sec, tm_min, tm_hour;
    int tm_mday;        /* 1-31 */
    int tm_mon;         /* 0-11 */
    int tm_year;        /* since 1900 */
    int tm_wday;        /* 0 = Sunday */
    int tm_yday;        /* 0-365 */
    int tm_isdst;       /* always -1: unknown */
};

time_t     time(time_t* out);               /* out may be NULL; -1 if there is no clock */
struct tm* localtime(const time_t* t);      /* every thread has one result, reused by the next call */
struct tm* gmtime(const time_t* t);
struct tm* localtime_r(const time_t* t, struct tm* out);
time_t     mktime(struct tm* t);            /* corrects values out of range, e.g. day 32 */

/* %Y %m %d %H %M %S %y %e %j %I %p %a %A %b %B %F %T %%. Returns the length, 0 if it doesn't fit. */
size_t     strftime(char* out, size_t size, const char* format, const struct tm* t);

#ifdef __cplusplus
}
#endif
