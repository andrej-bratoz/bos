// The cleanup macros are for C, so they are used here, in C, and the tests in
// cleanup.cpp call these functions. The leak checker of the test build fails
// the run if anything here isn't freed.
#include <sys/util.h>
#include <sys/list.h>
#include <sys/utf8-string.h>

static int g_freed;
static void count_free(void* data) { (void)data; g_freed++; }

int cleanup_frees_a_list_at_the_end_of_its_block(void) {
    g_freed = 0;
    {
        BOS_AUTO_LIST list = NULL;
        BOS_ListAppend(&list, &g_freed, count_free);
        BOS_ListAppend(&list, &g_freed, count_free);
    }
    return g_freed;         // 2
}

// Returns early from inside a loop, with three things to free.
bool cleanup_on_an_early_return(const char* name) {
    BOS_AUTO_STRING s = BOS_StringInitFromRaw(name);
    BOS_AUTO_FREE char* buffer = malloc(100);
    BOS_AUTO_LIST parts = BOS_StringSplit(s, ".");
    for (BOS_ListNode* n = parts; n; n = n->next)
        if (BOS_StringEqualsRaw(n->data, "ini"))
            return true;
    (void)buffer;
    return false;
}

bool cleanup_of_null_does_nothing(void) {
    BOS_AUTO_STRING s = NULL;
    BOS_AUTO_LIST l = NULL;
    BOS_AUTO_FREE void* p = NULL;
    BOS_AUTO_FILE f = NULL;
    (void)s; (void)l; (void)p; (void)f;
    return true;
}

// The string survives the scope: the caller frees it.
BOS_StringUTF8* cleanup_take_keeps_the_string(void) {
    BOS_AUTO_STRING s = BOS_StringInitFromRaw("kept");
    BOS_StringAppend(s, " čisto");
    return BOS_TAKE(s);
}

bool cleanup_closes_a_file(void) {
    BOS_AUTO_FILE f = tmpfile();
    return f != NULL && fputs("x", f) >= 0;
}
