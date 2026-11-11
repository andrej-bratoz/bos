#include "../bootloader/limine-bos-ifc.h"
#include "../drivers/driver_base.h"

void kernel_main(void *fb, int width, int height, int stride, int bpp) {
    dvScreen_Initialize(fb, width, height, stride, bpp);

    for(int i = 0; i < width; i++) {
        for(int j = 0; j < height; j++) {
            dvScreen_PutPixel(SCREEN_COLOR_WHITE + i + j, i, j);
        }
    }
}