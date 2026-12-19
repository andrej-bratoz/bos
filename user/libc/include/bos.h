/* Things only BinkOS has. */
#pragma once
#include <stdint.h>
#include <bos/event.h>
#include <bos/framebuffer.h>

#ifdef __cplusplus
extern "C" {
#endif

void     sleep_ms(uint64_t ms);
uint64_t uptime_ms(void);       /* since boot, in steps of 10 ms */

/* Take over the screen and draw on it directly. The text console stays hidden
   until the program ends; printf still reaches the serial port.
   Returns 0, or -1 with errno set. */
int map_framebuffer(struct bos_framebuffer* out);

/* Get the next keyboard or mouse event (see bos/event.h).
   timeout_ms: -1 = wait for one, 0 = don't wait, otherwise wait at most that long.
   Returns 1 if there is an event, 0 if not, -1 with errno set on an error.
   getchar() and friends take keys from the same stream, so use one or the other. */
int get_event(struct bos_event* out, int timeout_ms);

#ifdef __cplusplus
}
#endif
