#include "test.h"
#include <sys/ini.h>
#include <sys/list.h>
#include <sys/utf8-string.h>

#define INI_TEXT "[section_1]\nMode=800x600\nLang=si; default language = slovenian"
#define INI_TEXT2 "[section_1]\nMode=800x600\nLang=si; default language = slovenian\n[section_2]\nGfx2=16382\ntest=2\nx=4 ;yo yo!\n; this is a comment\n\n[section_3]\ntest=5"

TEST(BOS_Ini__parser_basic_case) {
    BOS_IniObject* nodes = NULL;
    BOS_AUTO_STRING text = BOS_StringInitFromRaw(INI_TEXT);
    BOS_IniConfigRead(text, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 3);

    BOS_IniObject* section = NULL;
    BOS_ListElementAt(nodes, 0, &section);
    BOS_IniConfigItem* section_name = (BOS_IniConfigItem*) section->data;
    CHECK(BOS_StringEqualsRaw(section_name->section, "section_1"));

    BOS_IniConfigItemObjectFree(&nodes);
}

TEST(BOS_Ini__parser_basic_case_raw) {
    BOS_IniObject* nodes = NULL;
    BOS_IniConfigRead_Raw(INI_TEXT, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 3);

    BOS_IniObject* section = NULL;
    BOS_ListElementAt(nodes, 0, &section);
    BOS_IniConfigItem* section_name = (BOS_IniConfigItem*) section->data;
    CHECK(BOS_StringEqualsRaw(section_name->section, "section_1"));

    BOS_IniConfigItemObjectFree(&nodes);
}

TEST(BOS_Ini__parser_get_secion_start) {
    BOS_IniObject* nodes = NULL;
    BOS_AUTO_STRING text = BOS_StringInitFromRaw(INI_TEXT2);
    BOS_IniConfigRead(text, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 9);

    BOS_IniObject* section_2 = NULL;
    BOS_AUTO_STRING section_name = BOS_StringInitFromRaw("section_2");
    BOS_IniConfigGetSectionStart(nodes, &section_2, section_name);
    CHECK(section_2);
    CHECK(BOS_StringEqualsRaw((const BOS_StringUTF8*) BOS_IniConfigItemAt(BOS_IniConfigNextItem(section_2))->key, "Gfx2"));
    
    BOS_IniConfigItemObjectFree(&nodes);
}

TEST(BOS_Ini__parser_get_secion_start_raw) {
    BOS_IniObject* nodes = NULL;
    BOS_IniConfigRead_Raw(INI_TEXT2, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 9);

    BOS_IniObject* section_2 = NULL;
    BOS_IniConfigGetSectionStart_Raw(nodes, &section_2, "section_2");
    CHECK(section_2);
    CHECK(BOS_StringEqualsRaw((const BOS_StringUTF8*) BOS_IniConfigItemAt(BOS_IniConfigNextItem(section_2))->key, "Gfx2"));
    
    BOS_IniConfigItemObjectFree(&nodes);
}

TEST(BOS_Ini__parser_get_secion_full) {
    BOS_IniObject* nodes = NULL;
    BOS_AUTO_STRING text = BOS_StringInitFromRaw(INI_TEXT2);
    BOS_IniConfigRead(text, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 9);

    BOS_IniObject* section_2_start = NULL;
    BOS_IniObject* section_2_end = NULL;
    BOS_AUTO_STRING section_name = BOS_StringInitFromRaw("section_2");
    BOS_IniConfigGetSection(nodes, &section_2_start, &section_2_end, section_name);
    CHECK(section_2_start);
    CHECK(section_2_end);

    CHECK(BOS_StringEqualsRaw((const BOS_StringUTF8*) BOS_IniConfigItemAt(section_2_start)->section, "section_2"));
    CHECK(BOS_StringEqualsRaw((const BOS_StringUTF8*) BOS_IniConfigItemAt(BOS_IniConfigNextItem(section_2_start))->key, "Gfx2"));
    CHECK(BOS_StringEqualsRaw((const BOS_StringUTF8*) BOS_IniConfigItemAt(BOS_IniConfigNextItem(section_2_start))->value, "16382"));
    
    CHECK(BOS_StringEqualsRaw((const BOS_StringUTF8*) BOS_IniConfigItemAt(section_2_end)->key, "x"));
    CHECK(BOS_StringEqualsRaw((const BOS_StringUTF8*) BOS_IniConfigItemAt(section_2_end)->value, "4"));

    BOS_IniConfigItemObjectFree(&nodes);
}

TEST(BOS_Ini__parser_get_secion_and_iterate) {
    BOS_IniObject* nodes = NULL;
    BOS_AUTO_STRING text = BOS_StringInitFromRaw(INI_TEXT2);
    BOS_IniConfigRead(text, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 9);

    BOS_IniObject* section_2_start = NULL;
    BOS_IniObject* section_2_end = NULL;
    BOS_AUTO_STRING section_name = BOS_StringInitFromRaw("section_2");
    BOS_IniConfigGetSection(nodes, &section_2_start, &section_2_end, section_name);
    CHECK(section_2_start);
    CHECK(section_2_end);

    int counter = 0;
    BOS_IniConfigGetSectionIterate(section_2_start, section_2_end,  [](BOS_IniConfigItem* a, void* b) {
        int * val = (int*)b;
        if(*val == 0) {
            BOS_StringEqualsRaw(a->section, "section_2");
        } else if(*val == 1) {
            BOS_StringEqualsRaw(a->key, "Gfx2");
        } else if(*val == 2) {
            BOS_StringEqualsRaw(a->key, "test");
        } else if(*val == 3) {
            BOS_StringEqualsRaw(a->key, "x");
        }
        if(*val > 3) CHECK(false);
        *val = *val + 1;
        return true;
    }, &counter);
    BOS_IniConfigItemObjectFree(&nodes);
}

TEST(BOS_Ini__parser_get_secion_and_iterate2) {
    BOS_IniObject* nodes = NULL;
    BOS_AUTO_STRING text = BOS_StringInitFromRaw(INI_TEXT2);
    BOS_IniConfigRead(text, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 9);

    BOS_IniObject* section_2_start = NULL;
    BOS_IniObject* section_2_end = NULL;
    BOS_AUTO_STRING section_name = BOS_StringInitFromRaw("section_2");
    BOS_IniConfigGetSection(nodes, &section_2_start, &section_2_end, section_name);
    CHECK(section_2_start);
    CHECK(section_2_end);

    int counter = 0;
    BOS_IniConfigGetSectionIterate(section_2_start, section_2_end,  [](BOS_IniConfigItem* a, void* b) {
        int * val = (int*)b;
        if(*val == 0) {
            BOS_StringEqualsRaw(a->section, "section_2");
        } else if(*val == 1) {
            BOS_StringEqualsRaw(a->key, "Gfx2");
            return false;
        } 
        if(*val > 1) CHECK(false);
        *val = *val + 1;
        return true;
    }, &counter);
    BOS_IniConfigItemObjectFree(&nodes);
}

TEST(BOS_Ini__find_kvp) {
    BOS_IniObject* nodes = NULL;
    BOS_AUTO_STRING text = BOS_StringInitFromRaw(INI_TEXT2);
    BOS_IniConfigRead(text, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 9);

    BOS_AUTO_STRING section_name = BOS_StringInitFromRaw("section_2");
    BOS_AUTO_STRING key_name = BOS_StringInitFromRaw("test");
    BOS_IniConfigItem* itm = NULL;
    BOS_IniConfigItemGetKVP(nodes, section_name, key_name, &itm);
    CHECK(BOS_StringEqualsRaw(itm->value, "2"));
    BOS_IniConfigItemObjectFree(&nodes);
}

TEST(BOS_Ini__find_kvp_raw) {
    BOS_IniObject* nodes = NULL;
    BOS_AUTO_STRING text = BOS_StringInitFromRaw(INI_TEXT2);
    BOS_IniConfigRead(text, &nodes);
    CHECK_EQ(BOS_ListLength(nodes), 9);

    BOS_IniConfigItem* itm = NULL;
    BOS_IniConfigItemGetKVP_Raw(nodes, "section_2", "test", &itm);
    CHECK(BOS_StringEqualsRaw(itm->value, "2"));
    BOS_IniConfigItemObjectFree(&nodes);
}