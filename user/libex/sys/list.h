// list.h: a singly linked list of pointers
// Part of sys.lib (user/libex/sys).
#pragma once
#include <stdbool.h>
#include "util.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void(*BOS_ListFreeFn)(void *);
typedef struct BOS_ListNode {
    void *data;
    struct BOS_ListNode *next;
    BOS_ListFreeFn free_fn;
} BOS_ListNode;
typedef void(*BOS_LinkedListApplyFn)(void *);

BOS_ListNode* BOS_ListCreate(void* data, BOS_ListFreeFn free_fn);
void BOS_ListFree(BOS_ListNode** root);
void BOS_ListAppend(BOS_ListNode** root, void* data,  BOS_ListFreeFn free_fn);
void BOS_ListPrepend(BOS_ListNode** root, void* data, BOS_ListFreeFn free_fn);
void BOS_ListElementAt(BOS_ListNode* root, int index, BOS_ListNode** el);
void BOS_ListRemoveFront(BOS_ListNode** root);
void BOS_ListRemoveBack(BOS_ListNode** root);
void BOS_ListRemoveAt(BOS_ListNode** root, int index);
int BOS_ListLength(BOS_ListNode* root);

#define BOS_AUTO_LIST       BOS_CLEANUP(BOS_ListFree) BOS_ListNode*

#ifdef __cplusplus
}
#endif
