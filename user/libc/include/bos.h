/* Things only BinkOS has. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void     sleep_ms(uint64_t ms);
uint64_t uptime_ms(void);       /* since boot, in steps of 10 ms */

#ifdef __cplusplus
}
#endif
