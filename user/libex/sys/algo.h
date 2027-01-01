#pragma once
#include <stddef.h>
#include "util.h"
#include "bigint.h"     // BOS_BigInteger

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*BOS_BinarySearchCmpFn)(const void*, const void*);
typedef enum {
    BOS_BINARY_SEARCH_ORDER_ASC,
    BOS_BINARY_SEARCH_ORDER_DESC
} BOS_BINARY_SEARCH_ORDER;
void* BOS_BinarySearch(void* array, void* item, BOS_u32 item_count, size_t item_size, BOS_BinarySearchCmpFn, BOS_BINARY_SEARCH_ORDER);


typedef enum BOS_HASH_ALGO_FNV1A64_Enum {
    BOS_HASH_ALGO_MD2,
    BOS_HASH_ALGO_MD4,
    BOS_HASH_ALGO_MD5,
    BOS_HASH_ALGO_SHA1,
    BOS_HASH_ALGO_SHA224,
    BOS_HASH_ALGO_SHA256,
    BOS_HASH_ALGO_SHA384,
    BOS_HASH_ALGO_SHA512_224,
    BOS_HASH_ALGO_SHA512_256,
    BOS_HASH_ALGO_SHA512,
    BOS_HASH_ALGO_SHA3_224,
    BOS_HASH_ALGO_SHA3_256,
    BOS_HASH_ALGO_SHA3_384,
    BOS_HASH_ALGO_SHA3_512,
    BOS_HASH_ALGO_FNV1A64
} BOS_HASH_ALGO;

// u64 not enough for most of them: see BOS_BigInteger (bigint.h)
BOS_u64 BOS_HashKey(const char* key, BOS_HASH_ALGO); 

#ifdef __cplusplus
}
#endif