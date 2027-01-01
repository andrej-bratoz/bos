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

static BOS_u64 BOS_HashKey_FNV1A64(const char* key) {
    const BOS_u64 FNV_OFFSET  = 14695981039346656037UL;
    const BOS_u64 FNV_PRIME  = 1099511628211UL;
    BOS_u64 hash = FNV_OFFSET;
    for (const char* p = key; *p; p++) {
        hash ^= (BOS_u64)(unsigned char)(*p);
        hash *= FNV_PRIME;
    }
    return hash;
}

BOS_u64 BOS_HashKey(const char* key, BOS_HASH_ALGO algo) {
    switch (algo)
    {
    case BOS_HASH_ALGO_FNV1A64:
        return BOS_HashKey_FNV1A64(key);
    
    default:
        return 0;
    }
}