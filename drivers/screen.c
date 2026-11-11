#include "screen.h"
static struct dvScreenDriverObject dvScreenDriverObjectCurrent;

void dvScreen_Initialize(void* buffer, int w, int h, int bpr, int bpp) {
    dvScreenDriverObjectCurrent.buffer = buffer;
    dvScreenDriverObjectCurrent.width = w;
    dvScreenDriverObjectCurrent.height = h;
    dvScreenDriverObjectCurrent.byes_per_row = bpr;
    dvScreenDriverObjectCurrent.bpp = bpp;
}

void dvScreen_PutPixel(bos_color_t color, int x, int y) {
    volatile uint32_t *row = (volatile uint32_t *)((uint8_t *)dvScreenDriverObjectCurrent.buffer + y * dvScreenDriverObjectCurrent.byes_per_row);
    row[x] = color;
}