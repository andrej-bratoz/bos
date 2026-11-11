#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

struct dvScreenDriverObject {
    void*   buffer;
    int     width;
    int     height;
    int     byes_per_row;
    int     bpp;
};

#define SCREEN_COLOR_XRGB(r,g,b)    (0 << 24 | r << 16 | g << 8 | b)
#define SCREEN_COLOR_WHITE          SCREEN_COLOR_XRGB(0xFF,0xFF,0xFF)

typedef uint32_t bos_color_t;

void dvScreen_Initialize(void* buffer, int w, int h, int bpr, int bpp);
void dvScreen_PutPixel(bos_color_t color, int x, int y);