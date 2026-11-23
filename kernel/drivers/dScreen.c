#include "dScreen.h"

BOS_DRIVER_CREATE_DISPATCH(Screen);

struct dvScreenDriverHandleObject {
    void*   buffer;
    int     width;
    int     height;
    int     byes_per_row;
    int     bpp;
    int     x;
    int     y;
};
struct dvScreenDriverHandleObject dvScreenDriverHandleObjectCurrent;
bos_handle_t dvScreen_Initialize(void* buffer, int w, int h, int bpr, int bpp);
void dvScreen_PutPixel(bos_handle_t, bos_color_t color, int x, int y);
void dvScreen_SetBlank(bos_handle_t, bos_color_t color);
void dvScreen_DrawRectangle(bos_handle_t, bos_color_t color, int x1, int y1, int x2, int y2);
void dvScreen_DrawFrame(bos_handle_t, struct dvScreenFrameDesc rect);

bos_handle_t dvScreen_Initialize(void* buffer, int w, int h, int bpr, int bpp) {
    dvScreenDriverHandleObjectCurrent.buffer = buffer;
    dvScreenDriverHandleObjectCurrent.width = w;
    dvScreenDriverHandleObjectCurrent.height = h;
    dvScreenDriverHandleObjectCurrent.byes_per_row = bpr;
    dvScreenDriverHandleObjectCurrent.bpp = bpp;
    return &dvScreenDriverHandleObjectCurrent;
}

void dvScreen_PutPixel(bos_handle_t hndl, bos_color_t color, int x, int y) {
    struct dvScreenDriverHandleObject* obj = (struct dvScreenDriverHandleObject*)hndl;
    volatile uint32_t *row = (volatile uint32_t *)((uint8_t *)obj->buffer + y * obj->byes_per_row);
    row[x] = color;
}

void dvScreen_SetBlank(bos_handle_t hndl, bos_color_t color) {
    struct dvScreenDriverHandleObject* obj = (struct dvScreenDriverHandleObject*)hndl;
    for(int i = 0; i < obj->width; i++) {
        for(int j = 0; j < obj->height; j++) {
            dvScreen_PutPixel(hndl, color, i, j);
        }
    }    
}

void dvScreen_DrawRectangle(bos_handle_t hndl, bos_color_t color, int x1, int y1, int x2, int y2) {
     for(int i = x1; i < x2; i++) {
        for(int j = y1; j < y2; j++) {
            dvScreen_PutPixel(hndl, color, i, j);
        }
    }   
}

void dvScreen_DrawFrame(bos_handle_t hndl, struct dvScreenFrameDesc rect) {
    if(rect.border_thickness > 0) {
        dvScreen_DrawRectangle(hndl, rect.border_color, rect.x1, rect.y1, rect.x2, rect.y2);
        dvScreen_DrawRectangle(hndl, rect.fill_color, rect.x1 + rect.border_thickness, rect.y1 + rect.border_thickness, 
            rect.x2 - rect.border_thickness, rect.y2 - rect.border_thickness);
    }
}

BOS_DRIVER_INIT_IMPL(Screen) {
    BOS_DRIVER_DDO(Screen).Initialize = dvScreen_Initialize;
    BOS_DRIVER_DDO(Screen).PutPixel =   dvScreen_PutPixel;
    BOS_DRIVER_DDO(Screen).SetBlank =   dvScreen_SetBlank;
    BOS_DRIVER_DDO(Screen).DrawFrame =  dvScreen_DrawFrame;
}