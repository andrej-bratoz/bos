#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "../../lib/bos_defines.h"

#define SCREEN_COLOR_XRGB(r,g,b)    (0 << 24 | r << 16 | g << 8 | b)
#define SCREEN_COLOR_WHITE          SCREEN_COLOR_XRGB(0xFF,0xFF,0xFF)

typedef uint32_t bos_color_t;

struct dvScreenFrameDesc {
    bos_color_t border_color;
    uint32_t border_thickness;
    bos_color_t fill_color;
    int x1; int x2; int y1; int y2;
};

BOS_DRIVER_INIT_IMPL(Screen);
typedef bos_handle_t (*dvScreen_Initialize_fn)(void*, int, int, int, int);
typedef void (*dvScreen_PutPixel_fn)(bos_handle_t, bos_color_t, int, int);
typedef void (*dvScreen_SetBlank_fn)(bos_handle_t hndl, bos_color_t color);
typedef void (*dvScreen_DrawFrame_fn)(bos_handle_t hndl, struct dvScreenFrameDesc rect);

BOS_DRIVER_DISPATCH(Screen) {
    dvScreen_Initialize_fn  Initialize;
    dvScreen_PutPixel_fn    PutPixel;
    dvScreen_SetBlank_fn    SetBlank;
    dvScreen_DrawFrame_fn   DrawFrame;
};