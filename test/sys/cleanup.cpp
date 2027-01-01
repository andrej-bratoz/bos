// Tests of the BOS_AUTO_... macros, which cleanup_helpers.c uses in C.
#include "test.h"
#include <sys/utf8-string.h>
#include <sys/util.h>

extern "C" {
    int             cleanup_frees_a_list_at_the_end_of_its_block(void);
    bool            cleanup_on_an_early_return(const char* name);
    bool            cleanup_of_null_does_nothing(void);
    BOS_StringUTF8* cleanup_take_keeps_the_string(void);
    bool            cleanup_closes_a_file(void);
}

TEST(BOS_Util__auto_cleanup_list) {
    CHECK_EQ(cleanup_frees_a_list_at_the_end_of_its_block(), 2);
}

TEST(BOS_Util__auto_free_early_return) {
    CHECK(cleanup_on_an_early_return("settings.ini"));
    CHECK(!cleanup_on_an_early_return("settings.txt"));
}

TEST(BOS_Util__null_variables_are_left_alone) {
    CHECK(cleanup_of_null_does_nothing());
}

TEST(BOS_Util__take_keeps_the_object) {
    BOS_StringUTF8* s = cleanup_take_keeps_the_string();
    CHECK_EQ(BOS_StringRaw(s), "kept čisto");
    BOS_StringFree(&s);
}

TEST(BOS_Util__auto_close_file) {
    CHECK(cleanup_closes_a_file());
}

TEST(BOS_Util__bos_types_expected_size) {
    CHECK(sizeof(BOS_u8) == 1);
    CHECK(sizeof(BOS_i8) == 1);

    CHECK(sizeof(BOS_u16) == 2);
    CHECK(sizeof(BOS_i16) == 2);

    CHECK(sizeof(BOS_u32) == 4);
    CHECK(sizeof(BOS_i32) == 4);

    CHECK(sizeof(BOS_u64) == 8);
    CHECK(sizeof(BOS_i64) == 8);
}