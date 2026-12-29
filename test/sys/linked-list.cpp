// Tests of the linked list in user/libex/sys. The library is C; its header
// has extern "C", so these C++ tests can call it.
#include "test.h"
#include <sys/list.h>

namespace {
    // Counts how often the list frees the data it holds.
    int g_freed;
    void count_free(void*) { g_freed++; }

    // The data of the n-th node, from 0, or null if the list is shorter.
    void* data_at(BOS_ListNode* node, int n) {
        for (; node && n > 0; n--)
            node = node->next;
        return node ? node->data : nullptr;
    }

    int length(BOS_ListNode* node) {
        int n = 0;
        for (; node; node = node->next)
            n++;
        return n;
    }

    int a, b, c;        // their addresses are the data
}

TEST(BOS_List__create_makes_one_node) {
    BOS_ListNode* list = BOS_ListCreate(&a, nullptr);
    REQUIRE(list != nullptr);
    CHECK(list->data == &a);
    CHECK(list->next == nullptr);
    BOS_ListFree(&list);
    CHECK(list == nullptr);
}

TEST(BOS_List__append_adds_at_the_end) {
    BOS_ListNode* list = BOS_ListCreate(&a, nullptr);
    BOS_ListAppend(&list, &b, nullptr);
    BOS_ListAppend(&list, &c, nullptr);
    CHECK_EQ(length(list), 3);
    CHECK(data_at(list, 0) == &a);
    CHECK(data_at(list, 1) == &b);
    CHECK(data_at(list, 2) == &c);
    BOS_ListFree(&list);
}

TEST(BOS_List__prepend_adds_at_the_front) {
    BOS_ListNode* list = BOS_ListCreate(&b, nullptr);
    BOS_ListPrepend(&list, &a, nullptr);
    CHECK_EQ(length(list), 2);
    CHECK(data_at(list, 0) == &a);
    CHECK(data_at(list, 1) == &b);
    BOS_ListFree(&list);
}

TEST(BOS_List__an_empty_list_is_null) {
    BOS_ListNode* list = nullptr;
    BOS_ListAppend(&list, &a, nullptr);
    CHECK_EQ(length(list), 1);
    BOS_ListPrepend(&list, &b, nullptr);
    CHECK_EQ(length(list), 2);
    CHECK(data_at(list, 0) == &b);
    BOS_ListFree(&list);
    BOS_ListFree(&list);      // freeing an empty list does nothing
    CHECK(list == nullptr);
}

TEST(BOS_List__free_frees_the_data_of_every_node) {
    g_freed = 0;
    BOS_ListNode* list = BOS_ListCreate(&a, count_free);
    BOS_ListAppend(&list, &b, count_free);
    BOS_ListAppend(&list, &c, nullptr);       // this one's data isn't ours to free
    BOS_ListFree(&list);
    CHECK_EQ(g_freed, 2);
    CHECK(list == nullptr);
}

TEST(BOS_List__count_size_of_list) {
    g_freed = 0;
    BOS_ListNode* list = BOS_ListCreate(&a, count_free);
    CHECK_EQ(BOS_ListLength(list), 1);
    CHECK_EQ(BOS_ListLength(list), length(list));
    BOS_ListAppend(&list, &b, count_free);
    CHECK_EQ(BOS_ListLength(list), 2);
    CHECK_EQ(BOS_ListLength(list), length(list));
    BOS_ListAppend(&list, &c, nullptr);       // this one's data isn't ours to free
    CHECK_EQ(BOS_ListLength(list), 3);
    CHECK_EQ(BOS_ListLength(list), length(list));
    BOS_ListFree(&list);
}

TEST(BOS_List__remove_front_of_list) {
    g_freed = 0;
    BOS_ListNode* list = BOS_ListCreate(&a, count_free);
    CHECK_EQ(BOS_ListLength(list), 1);
    BOS_ListAppend(&list, &b, count_free);
    CHECK_EQ(BOS_ListLength(list), 2);
    BOS_ListAppend(&list, &c, nullptr);       // this one's data isn't ours to free
    CHECK_EQ(BOS_ListLength(list), 3);

    BOS_ListRemoveFront(&list);
    CHECK_EQ(list->data, &b);
    CHECK_EQ(BOS_ListLength(list), 2);

    BOS_ListFree(&list);
}

TEST(BOS_List__remove_back_of_list) {
    g_freed = 0;
    BOS_ListNode* list = BOS_ListCreate(&a, count_free);
    CHECK_EQ(BOS_ListLength(list), 1);
    BOS_ListAppend(&list, &b, count_free);
    CHECK_EQ(BOS_ListLength(list), 2);
    BOS_ListAppend(&list, &c, nullptr);       // this one's data isn't ours to free
    CHECK_EQ(BOS_ListLength(list), 3);

    BOS_ListRemoveBack(&list);
    CHECK_EQ(BOS_ListLength(list), 2);
    CHECK_EQ(data_at(list,0), &a);
    CHECK_EQ(data_at(list,1), &b);
    BOS_ListFree(&list);
}

TEST(BOS_List__remove_at_index) {
    g_freed = 0;
    BOS_ListNode* list = BOS_ListCreate(&a, count_free);
    CHECK_EQ(BOS_ListLength(list), 1);
    BOS_ListAppend(&list, &b, count_free);
    CHECK_EQ(BOS_ListLength(list), 2);
    BOS_ListAppend(&list, &c, nullptr);       // this one's data isn't ours to free
    CHECK_EQ(BOS_ListLength(list), 3);

    BOS_ListRemoveAt(&list,1);
    CHECK_EQ(BOS_ListLength(list), 2);
    CHECK_EQ(data_at(list,0), &a);
    CHECK_EQ(data_at(list,1), &c);
    BOS_ListFree(&list);
}

TEST(BOS_List__remove_at_index_2) {
    g_freed = 0;
    BOS_ListNode* list = BOS_ListCreate(&a, count_free);
    CHECK_EQ(BOS_ListLength(list), 1);
    BOS_ListAppend(&list, &b, count_free);
    CHECK_EQ(BOS_ListLength(list), 2);
    BOS_ListAppend(&list, &c, nullptr);       // this one's data isn't ours to free
    CHECK_EQ(BOS_ListLength(list), 3);

    BOS_ListRemoveAt(&list,5);
    CHECK_EQ(BOS_ListLength(list), 3);
    CHECK_EQ(data_at(list,0), &a);
    CHECK_EQ(data_at(list,1), &b);
    CHECK_EQ(data_at(list,2), &c);
    BOS_ListFree(&list);
}

TEST(BOS_List__remove_at_index_3) {
    g_freed = 0;
    BOS_ListNode* list = BOS_ListCreate(&a, count_free);
    CHECK_EQ(BOS_ListLength(list), 1);
    BOS_ListAppend(&list, &b, count_free);
    CHECK_EQ(BOS_ListLength(list), 2);
    BOS_ListAppend(&list, &c, nullptr);       // this one's data isn't ours to free
    CHECK_EQ(BOS_ListLength(list), 3);

    BOS_ListRemoveAt(&list,2);
    CHECK_EQ(BOS_ListLength(list), 2);
    CHECK_EQ(data_at(list,0), &a);
    CHECK_EQ(data_at(list,1), &b);
    BOS_ListFree(&list);
}

TEST(BOS_List__get_element_at) {
    g_freed = 0;
    BOS_ListNode* list = BOS_ListCreate(&a, count_free);
    CHECK_EQ(BOS_ListLength(list), 1);
    BOS_ListAppend(&list, &b, count_free);
    CHECK_EQ(BOS_ListLength(list), 2);
    BOS_ListAppend(&list, &c, nullptr);       // this one's data isn't ours to free
    CHECK_EQ(BOS_ListLength(list), 3);

    {
        BOS_ListNode* el = NULL;
        BOS_ListElementAt(list, 0, &el);
        CHECK_EQ(el->data, &a);
    }

    {
        BOS_ListNode* el = NULL;
        BOS_ListElementAt(list, 1, &el);
        CHECK_EQ(el->data, &b);
    }

    {
        BOS_ListNode* el = NULL;
        BOS_ListElementAt(list, 2, &el);
        CHECK_EQ(el->data, &c);
    }

    {
        BOS_ListNode* el = NULL;
        BOS_ListElementAt(list, 4, &el);
        CHECK_EQ(el, (void*)NULL);
    }

    BOS_ListFree(&list);
}