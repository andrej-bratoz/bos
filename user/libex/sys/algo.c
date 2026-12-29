#include "algo.h"

void* BOS_BinarySearch(void* array, void* item, BOS_u32 item_count, size_t item_size, BOS_BinarySearchCmpFn fn, BOS_BINARY_SEARCH_ORDER or) {
    if(!array || !item || !fn || !item_size || !item_count) return NULL;
    size_t low = 0;
    size_t high = item_count;

    if(item_count == 1) { if(fn(array, item) == 0) return array; else return NULL; }

    while(low < high) {
        size_t mid = (low + high) / 2;
        int c = fn(array + mid * item_size, item);
        if(c == 0) return array + mid * item_size;
        else if(c > 0 && or == BOS_BINARY_SEARCH_ORDER_ASC) low = mid + 1;
        else if(c < 0 && or == BOS_BINARY_SEARCH_ORDER_DESC) low = mid + 1;
        else high = mid;
    } 
    return NULL;
}