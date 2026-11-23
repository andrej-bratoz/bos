#pragma once
#include <stdint.h>
#include "kIO.h"
#include "kSerial.h"

void kprintf_serial(const char *fmt, ...);
typedef void (*kernel_printer_fn)(const char *fmt, ...);
struct KernelPrint {
    kernel_printer_fn Out;
}; 
#define kPrint ((struct KernelPrint){ .Out = kprintf_serial })