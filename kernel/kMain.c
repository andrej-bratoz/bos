#include "../bootloader/limine-bos-ifc.h"
#include "../drivers/bos_drivers.h"
#include "kSerial.h"

BOS_DRIVER_USE_DISPATCH(Screen);

void kernel_main(void *fb, int width, int height, int stride, int bpp) {
    kSerialInit();
    kprintf("%s\n", "============ binkOS Kernel Start ============");

    kprintf("%s\n", "Initializing Screen Buffer Manager");
    BOS_DRIVER_INIT(Screen);


    // Start of BinkOS
    struct dvScreenFrameDesc frame_data = {
        .border_color = SCREEN_COLOR_XRGB(0,255,0), 
        .border_thickness = 2, 
        .fill_color = SCREEN_COLOR_XRGB(255,0,0), 
        .x1 = 100,
        .y1 = 150,
        .x2 = 600,
        .y2 = 200
    };


    bos_handle_t handle = BOS_DRIVER_DDO(Screen).Initialize(fb, width, height, stride, bpp);
    BOS_DRIVER_DDO(Screen).SetBlank(handle, SCREEN_COLOR_XRGB(0,0,0));
    BOS_DRIVER_DDO(Screen).SetBlank(handle, SCREEN_COLOR_XRGB(0,255,0));
    BOS_DRIVER_DDO(Screen).DrawFrame(handle, frame_data);
}