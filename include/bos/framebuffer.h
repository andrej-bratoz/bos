/* The screen, as handed to a program by BOS_SYS_MAP_FRAMEBUFFER. Plain C. */
#pragma once
#include <stdint.h>

struct bos_framebuffer {
    uint32_t* pixels;       /* first pixel of the top row, 32 bits per pixel */
    uint32_t  width;        /* in pixels */
    uint32_t  height;
    uint32_t  pitch;        /* BYTES from one row to the next; can be more than width * 4 */
    /* A pixel is (red << red_shift) | (green << green_shift) | (blue << blue_shift),
       each channel 0-255. */
    uint8_t   red_shift, green_shift, blue_shift;
    uint8_t   reserved;
};
