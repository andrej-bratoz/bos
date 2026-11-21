#pragma once
#include <stdint.h>
#include "kprintf.h"
#include "serial.h"

void kprintf(const char *fmt, ...);
void kprintln(const char *fmt, ...);