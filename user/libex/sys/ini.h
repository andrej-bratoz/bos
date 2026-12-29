// ini.h: reading INI configuration files
// Part of sys.lib (user/libex/sys).
#pragma once
#include <stdbool.h>
#include "util.h"
#include "list.h"
#include "utf8-string.h"

#ifdef __cplusplus
extern "C" {
#endif

// INI Config Read
typedef enum {
    INI_ENTRY_TYPE_HEADER,
    INI_ENTRY_TYPE_KVP
} BOS_IniCofigEntryType;
typedef struct BOS_IniConfigItem {
    BOS_IniCofigEntryType type;
    BOS_StringUTF8* key;
    BOS_StringUTF8* value;
    BOS_StringUTF8* section;
} BOS_IniConfigItem;

typedef BOS_ListNode BOS_IniObject;
typedef bool (*BOS_IniSectionIteratorFn)(BOS_IniConfigItem*, void*);

void BOS_IniConfigRead(const BOS_StringUTF8* input, BOS_IniObject** items);
void BOS_IniConfigRead_Raw(const char* input, BOS_IniObject** items);
void BOS_IniConfigGetSectionStart(const BOS_IniObject* items, BOS_IniObject** section_ptr, const BOS_StringUTF8* name);
void BOS_IniConfigGetSectionStart_Raw(const BOS_IniObject* items, BOS_IniObject** section_ptr, const char* name);
void BOS_IniConfigGetSection(const BOS_IniObject* items, BOS_IniObject** section_start, BOS_IniObject** section_end, const BOS_StringUTF8* name);
void BOS_IniConfigGetSection_Raw(const BOS_IniObject* items, BOS_IniObject** section_start, BOS_IniObject** section_end, const char* name);
void BOS_IniConfigGetSectionIterate(const BOS_IniObject* section_start, const BOS_IniObject* section_end, BOS_IniSectionIteratorFn, void* user_obj);
void BOS_IniConfigItemGetKVP(const BOS_IniObject* items, const BOS_StringUTF8* section, const BOS_StringUTF8* key, BOS_IniConfigItem** item);
void BOS_IniConfigItemGetKVP_Raw(const BOS_IniObject* items, const char* section, const char* key, BOS_IniConfigItem** item);
void BOS_IniConfigItemObtain(const BOS_IniObject* item, BOS_IniConfigItem** result);
void BOS_IniConfigItemObjectFree(BOS_IniObject** item);
void BOS_IniConfigItemDestroy(void* item);
//
BOS_IniObject* BOS_IniConfigNextItem(const BOS_IniObject* item);
BOS_IniConfigItem* BOS_IniConfigItemAt(const BOS_IniObject* item);

#define BOS_AUTO_INI_OBJ    BOS_CLEANUP(BOS_IniConfigItemObjectFree) BOS_IniObject*

#ifdef __cplusplus
}
#endif
