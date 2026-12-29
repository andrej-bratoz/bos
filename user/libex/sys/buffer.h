#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "util.h"
#include "utf8-string.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct BOS_Buffer BOS_Buffer;

BOS_Buffer* BOS_BufferCreate(size_t preallocate);
BOS_Buffer* BOS_BufferFromRawMemory(void* memory, size_t size);
size_t      BOS_BufferAllocated(const BOS_Buffer* buffer);
size_t      BOS_BufferUsed(const BOS_Buffer* buffer);
// 
void        BOS_BufferPush8(BOS_Buffer* buffer, BOS_u8 ch);
void        BOS_BufferPush16(BOS_Buffer* buffer, BOS_u16 ch);
void        BOS_BufferPush32(BOS_Buffer* buffer, BOS_u32 ch);
void        BOS_BufferPush64(BOS_Buffer* buffer, BOS_u64 ch);
void        BOS_BufferPushStr(BOS_Buffer* buffer, const BOS_StringUTF8* str);
void        BOS_BufferPushMem(BOS_Buffer* buffer, void* mem, size_t length);

#ifdef __cplusplus
}
#endif
