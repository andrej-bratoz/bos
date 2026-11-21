#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "screen.h"

#define xDRIVER_ID(a, b, c, d) (a << 24 | b << 16 | c << 8 | d)
#define DRIVER_ID_SCREEN xDRIVER_ID('S', 'C', 'R', 'N')