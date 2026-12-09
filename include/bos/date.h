/* Date and time, as returned by BOS_SYS_GET_DATE. Plain C. */
#pragma once
#include <stdint.h>

struct bos_date {
    uint16_t year;          /* 2026 */
    uint8_t  month;         /* 1-12 */
    uint8_t  day;           /* 1-31 */
    uint8_t  hour;          /* 0-23 */
    uint8_t  minute;        /* 0-59 */
    uint8_t  second;        /* 0-59 */
    uint8_t  reserved;
};
