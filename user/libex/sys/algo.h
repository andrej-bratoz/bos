#pragma once
#include <stddef.h>
#include "util.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*BOS_BinarySearchCmpFn)(const void*, const void*);
typedef enum {
    BOS_BINARY_SEARCH_ORDER_ASC,
    BOS_BINARY_SEARCH_ORDER_DESC
} BOS_BINARY_SEARCH_ORDER;
void* BOS_BinarySearch(void* array, void* item, BOS_u32 item_count, size_t item_size, BOS_BinarySearchCmpFn, BOS_BINARY_SEARCH_ORDER);

#ifdef __cplusplus
}
#endif