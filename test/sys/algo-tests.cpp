#include "test.h"
#include <sys/algo.h>

TEST(BOS_Algo__BinarySearch_1) {
    int items [] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
    int item = 8;
    int* fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_ASC);
    CHECK_EQ(*fund, 8);
}

TEST(BOS_Algo__BinarySearch_2) {
    int items [] = {16, 15, 14, 13 ,12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
    int item = 8;
    int* fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_DESC);
    CHECK_EQ(*fund, 8);
}

TEST(BOS_Algo__BinarySearch_3) {
    int items [] = {16, 15, 14, 13 ,12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
    int item = 17;
    int* fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_DESC);
    CHECK(fund == NULL);
}

TEST(BOS_Algo__BinarySearch_4) {
    int items [] = {16};
    int item = 16;
    int* fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_DESC);
    CHECK(*fund == 16);
}

TEST(BOS_Algo__BinarySearch_5) {
    int items [] = {};
    int item = 16;
    int* fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_DESC);
    CHECK(fund == NULL);
}

TEST(BOS_Algo__BinarySearch_6) {
    int items [] = {1,2,3};
    int item = 3;
    int* fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_ASC);
    CHECK(*fund == 3);

    item = 1;
    fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_ASC);
    CHECK(*fund == 1);

    item = 2;
    fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_ASC);
    CHECK(*fund == 2);

    item = 4;
    fund = (int*)BOS_BinarySearch(items, &item, sizeof(items)/sizeof(int), sizeof(int), [](const void* cur_element, const void* search_el) -> int {
        int* ce = (int*) cur_element;
        int* se = (int*) search_el;

        if(*se == *ce) return 0;
        if(*se < *ce) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_ASC);
    CHECK(fund == NULL);
}

TEST(BOS_Algo__BinarySearch_7) {
    struct kvp {
        const char* val;
        int key;
    };
    int element_size = sizeof(kvp);
    kvp items [] = {{"Hello worold", 1}, {"Goodbye world", 2}, {"New world", 3}, {"Something world", 4}};
    int item = 3;
    kvp* fund = (kvp*)BOS_BinarySearch(items, &item, sizeof(items)/element_size, element_size, [](const void* cur_element, const void* search_el) -> int {
        kvp* ce = (kvp*) cur_element;
        int* se = (int*) search_el;
        if(*se == ce->key) return 0;
        if(*se < ce->key) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_ASC);
    CHECK(strcmp(fund->val, "New world") == 0);
}

TEST(BOS_Algo__BinarySearch_8) {
    struct kvp {
        const char* val;
        int key;
    };
    int element_size = sizeof(kvp);
    kvp items [] = {{"Hello worold", 7}, {"Goodbye world", 4}, {"New world", 3}, {"Something world", 2}};
    int item = 3;
    kvp* fund = (kvp*)BOS_BinarySearch(items, &item, sizeof(items)/element_size, element_size, [](const void* cur_element, const void* search_el) -> int {
        kvp* ce = (kvp*) cur_element;
        int* se = (int*) search_el;
        if(*se == ce->key) return 0;
        if(*se < ce->key) return -1;
        return 1;
    }, BOS_BINARY_SEARCH_ORDER_DESC);
    CHECK(strcmp(fund->val, "New world") == 0);
}

TEST(BOS_Algo__BinarySearch_9) {
    struct kvp {
        const char* val;
        int key;
    };
    int element_size = sizeof(kvp);
    kvp items [] = {{"Hello worold", 7}, {"Goodbye world", 4}, {"New world", 3}, {"Something world", 2}};
    int item = 3;
    {
        kvp* fund = (kvp*)BOS_BinarySearch(items, &item, 0, element_size, [](const void* cur_element, const void* search_el) -> int {
            kvp* ce = (kvp*) cur_element;
            int* se = (int*) search_el;
            if(*se == ce->key) return 0;
            if(*se < ce->key) return -1;
            return 1;
        }, BOS_BINARY_SEARCH_ORDER_DESC);
        CHECK(fund == NULL);
    }
    {
        kvp* fund = (kvp*)BOS_BinarySearch(NULL, &item, 0, element_size, [](const void* cur_element, const void* search_el) -> int {
            kvp* ce = (kvp*) cur_element;
            int* se = (int*) search_el;
            if(*se == ce->key) return 0;
            if(*se < ce->key) return -1;
            return 1;
        }, BOS_BINARY_SEARCH_ORDER_DESC);
        CHECK(fund == NULL);
    }

    {
        kvp* fund = (kvp*)BOS_BinarySearch(NULL, &item, 0, element_size, [](const void* cur_element, const void* search_el) -> int {
            kvp* ce = (kvp*) cur_element;
            int* se = (int*) search_el;
            if(*se == ce->key) return 0;
            if(*se < ce->key) return -1;
            return 1;
        }, BOS_BINARY_SEARCH_ORDER_DESC);
        CHECK(fund == NULL);
    }

     {
        kvp* fund = (kvp*)BOS_BinarySearch(items, &item, sizeof(items)/element_size, 0, [](const void* cur_element, const void* search_el) -> int {
            kvp* ce = (kvp*) cur_element;
            int* se = (int*) search_el;
            if(*se == ce->key) return 0;
            if(*se < ce->key) return -1;
            return 1;
        }, BOS_BINARY_SEARCH_ORDER_DESC);
        CHECK(fund == NULL);
    }
}

TEST(BOS_Algo__Hash_Key_FNV1A64) {
    CHECK_EQ(BOS_HashKey("hello", BOS_HASH_ALGO_FNV1A64_Enum::BOS_HASH_ALGO_FNV1A64), (BOS_u64)0xa430d84680aabd0b);
    CHECK_EQ(BOS_HashKey("Hello world, how is it?", BOS_HASH_ALGO_FNV1A64_Enum::BOS_HASH_ALGO_FNV1A64), (BOS_u64)0x1c0a248b2d8f7a47);
}