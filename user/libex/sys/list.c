#include "list.h"

static void _BOS_LinkedListPvt_DisposeOfElementData(BOS_ListNode* node) {
    if(!node) {return;}
    if(node->free_fn) node->free_fn(node->data);
}

BOS_ListNode* BOS_ListCreate(void* data, BOS_ListFreeFn free_fn) {
    BOS_ListNode* root_node = malloc(sizeof(*root_node));
    if(!root_node) return NULL;
    root_node->data = data;
    root_node->free_fn = free_fn;
    root_node->next = NULL;
    return root_node;
}

void BOS_ListFree(BOS_ListNode** root) {
    if((!root) || (! *root)) { return; }
    BOS_ListNode* orig_node = *root;
    while(orig_node) {
        if(orig_node->free_fn) {
            orig_node->free_fn(orig_node->data);
        }
        BOS_ListNode* next_node = orig_node->next;
        free(orig_node);
        orig_node = next_node;
    }
    *root = NULL;
}

void BOS_ListAppend(BOS_ListNode** root, void* data,  BOS_ListFreeFn free_fn) {
    if(!root) return;
    if(!*root) {
        *root = BOS_ListCreate(data, free_fn);
        return;
    }
    BOS_ListNode* copy_root = *root;
    while(copy_root->next) {
        copy_root = copy_root->next;
    }
    copy_root->next = BOS_ListCreate(data, free_fn);
}

void BOS_ListPrepend(BOS_ListNode** root, void* data, BOS_ListFreeFn free_fn) {
    if(!root) return;
    BOS_ListNode* new_root = BOS_ListCreate(data, free_fn);
    if(!new_root) return;
    new_root->next = *root;
    *root = new_root;
}

int BOS_ListLength(BOS_ListNode* root) {
    if(!root) return 0;
    int count = 0;
    BOS_ListNode* new_root = root;
    while(new_root) {
        count++;
        new_root = new_root->next;
    }
    return count;
}

void BOS_ListRemoveFront(BOS_ListNode** root) {
    if(!root) return;
    BOS_ListNode* front = *root;
    if(!front) return;
    if(front->free_fn) front->free_fn(front->data);
    front->data = NULL;
    front->free_fn = NULL; 
    *root = front->next;
    free(front);
}

void BOS_ListElementAt(BOS_ListNode* root, int index, BOS_ListNode** el) {
    if(!root) { *el = NULL; return; }
    BOS_ListNode* new_root = root;
    for(int i = 0; i < index; i++) {
        if(new_root->next == NULL) { *el = NULL; return; }
        new_root = new_root->next;
    }
    *el = new_root;
}

void BOS_ListRemoveBack(BOS_ListNode** root) {
    if(!root) return;
    BOS_ListNode* new_root = *root;
    int length = BOS_ListLength(new_root);
    if(length == 0) return;
    if(length == 1) {
        _BOS_LinkedListPvt_DisposeOfElementData(new_root);
        free(new_root);
        *root = NULL;
        return;
    }

    BOS_ListNode* item_to_delete_parent = NULL;
    BOS_ListElementAt(new_root, length - 2, &item_to_delete_parent); 
    if(item_to_delete_parent) {
        BOS_ListNode* item_to_delete = item_to_delete_parent->next;
        if(item_to_delete) {
            if(item_to_delete->free_fn) item_to_delete->free_fn(item_to_delete->data);
            free(item_to_delete);
            item_to_delete_parent->next = NULL;
        }
    }
}

void BOS_ListRemoveAt(BOS_ListNode** root, int index) {
    if(!root) return;
    BOS_ListNode* new_root = *root;
    int length = BOS_ListLength(new_root);
    if(length <= 0) return;
    if(index < 0 || index >= length) return;
    if(index == length - 1) {
        BOS_ListRemoveBack(root);
        return;
    }
    BOS_ListNode* parent = NULL;
    BOS_ListElementAt(new_root, index -1, &parent);
    if(!parent) return;
    BOS_ListNode* new_child = parent->next->next;
    BOS_ListNode* el_to_delete = parent->next;
    parent->next = new_child;
    if(el_to_delete->free_fn) el_to_delete->free_fn(el_to_delete->data);
    free(el_to_delete);
}