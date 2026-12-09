#include <bos.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define DAY (24 * 60 * 60)

/* Division that rounds down for negative numbers too. */
static int64_t floor_div(int64_t a, int64_t b) { return a / b - (a % b < 0); }

static int is_leap(int64_t year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

/* Days from 1970-01-01 to January 1st of a year. */
static int64_t days_to_year(int64_t year) {
    int64_t y = year - 1;
    return 365 * (year - 1970) + (floor_div(y, 4) - floor_div(y, 100) + floor_div(y, 400)) - 477;
}

/* Days before each month; the second row is for leap years. */
static const short days_to_month[2][13] = {
    { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 },
    { 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366 },
};

struct tm* localtime_r(const time_t* time, struct tm* t) {
    int64_t days = floor_div(*time, DAY);
    int seconds = (int)(*time - days * DAY);
    /* A first guess that is never too late; go on from there. */
    int64_t year = 1970 + floor_div(days, days < 0 ? 365 : 366);
    while (days >= days_to_year(year + 1))
        year++;
    int yday = (int)(days - days_to_year(year));
    const short* months = days_to_month[is_leap(year)];
    int month = 0;
    while (yday >= months[month + 1])
        month++;

    t->tm_sec   = seconds % 60;
    t->tm_min   = seconds / 60 % 60;
    t->tm_hour  = seconds / 3600;
    t->tm_mday  = yday - months[month] + 1;
    t->tm_mon   = month;
    t->tm_year  = (int)(year - 1900);
    t->tm_wday  = (int)(days + 4 - 7 * floor_div(days + 4, 7));     /* 1970 began on a Thursday */
    t->tm_yday  = yday;
    t->tm_isdst = -1;
    return t;
}

struct tm* localtime(const time_t* t) {
    static _Thread_local struct tm result;
    return localtime_r(t, &result);
}

struct tm* gmtime(const time_t* t) { return localtime(t); }

time_t mktime(struct tm* t) {
    int64_t year = t->tm_year + 1900LL + floor_div(t->tm_mon, 12);
    int month = (int)(t->tm_mon - 12 * floor_div(t->tm_mon, 12));
    int64_t days = days_to_year(year) + days_to_month[is_leap(year)][month] + t->tm_mday - 1;
    time_t result = days * DAY + t->tm_hour * 3600LL + t->tm_min * 60LL + t->tm_sec;
    localtime_r(&result, t);
    return result;
}

static time_t from_date(const struct bos_date* d) {
    struct tm t = { .tm_year = d->year - 1900, .tm_mon = d->month - 1, .tm_mday = d->day,
                    .tm_hour = d->hour, .tm_min = d->minute, .tm_sec = d->second };
    return mktime(&t);
}

time_t time(time_t* out) {
    struct bos_date d;
    time_t now = get_date(&d) == 0 ? from_date(&d) : -1;
    if (out)
        *out = now;
    return now;
}

size_t strftime(char* out, size_t size, const char* format, const struct tm* t) {
    static const char* const days[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday",
                                        "Friday", "Saturday" };
    static const char* const months[] = { "January", "February", "March", "April", "May", "June", "July",
                                          "August", "September", "October", "November", "December" };
    const char* day   = t->tm_wday >= 0 && t->tm_wday < 7  ? days[t->tm_wday]  : "?";
    const char* month = t->tm_mon  >= 0 && t->tm_mon  < 12 ? months[t->tm_mon] : "?";
    int year = t->tm_year + 1900;
    size_t used = 0;
    for (; *format; format++) {
        char text[40];
        if (*format != '%' || !format[1]) {
            text[0] = *format;
            text[1] = '\0';
        } else {
            switch (*++format) {
            case 'Y': snprintf(text, sizeof(text), "%d", year); break;
            case 'y': snprintf(text, sizeof(text), "%02d", (year % 100 + 100) % 100); break;
            case 'm': snprintf(text, sizeof(text), "%02d", t->tm_mon + 1); break;
            case 'd': snprintf(text, sizeof(text), "%02d", t->tm_mday); break;
            case 'e': snprintf(text, sizeof(text), "%2d", t->tm_mday); break;
            case 'j': snprintf(text, sizeof(text), "%03d", t->tm_yday + 1); break;
            case 'H': snprintf(text, sizeof(text), "%02d", t->tm_hour); break;
            case 'I': snprintf(text, sizeof(text), "%02d", (t->tm_hour + 11) % 12 + 1); break;
            case 'p': snprintf(text, sizeof(text), "%s", t->tm_hour < 12 ? "AM" : "PM"); break;
            case 'M': snprintf(text, sizeof(text), "%02d", t->tm_min); break;
            case 'S': snprintf(text, sizeof(text), "%02d", t->tm_sec); break;
            case 'a': snprintf(text, sizeof(text), "%.3s", day); break;
            case 'A': snprintf(text, sizeof(text), "%s", day); break;
            case 'b': snprintf(text, sizeof(text), "%.3s", month); break;
            case 'B': snprintf(text, sizeof(text), "%s", month); break;
            case 'F': snprintf(text, sizeof(text), "%d-%02d-%02d", year, t->tm_mon + 1, t->tm_mday); break;
            case 'T': snprintf(text, sizeof(text), "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec); break;
            case '%': snprintf(text, sizeof(text), "%%"); break;
            default:  snprintf(text, sizeof(text), "%%%c", *format); break;     /* unknown: as written */
            }
        }
        size_t length = strlen(text);
        if (used + length >= size)
            return 0;
        memcpy(out + used, text, length);
        used += length;
    }
    if (size == 0)
        return 0;
    out[used] = '\0';
    return used;
}

/* Here rather than in syscall.c, because it needs from_date. */
int stat(const char* path, struct stat* out) {
    struct bos_file_info info;
    if (file_info(path, &info) < 0)
        return -1;
    out->st_mode = (info.directory ? S_IFDIR : S_IFREG) | (info.read_only ? 0444 : 0666);
    out->st_size = info.size;
    out->st_mtime = info.modified.year ? from_date(&info.modified) : 0;
    return 0;
}
