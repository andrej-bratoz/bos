#include "ini.h"
#include "regex.h"

void BOS_IniConfigItemDestroy(void* item) {
    BOS_IniConfigItem* val = item;
    if(!val) return;
    if(val->key) BOS_StringFree(&(val->key));
    if(val->value) BOS_StringFree(&(val->value));
    if(val->section) BOS_StringFree(&(val->section));
    free(val);
}

void BOS_IniConfigRead(const BOS_StringUTF8* input, BOS_IniObject** items) {
    if(!items) return;
    if(!input) return;
    
    *items = BOS_ListCreate(BOS_StringCreate(), BOS_StringFreeData);
    BOS_StringUTF8* current_line = BOS_StringCreate();
    int length = BOS_StringLength(input);
    for(int i = 0; i < length; i++) {
        uint32_t ch = BOS_StringCharAt(input,i);
        if(ch != '\n') {
            BOS_StringAppendChar(current_line, ch);
            if(i < length -1) continue;
        } 
        BOS_StringTrim(current_line);

        // empty line or comment line
        size_t current_line_len = BOS_StringLength(current_line);
        if(current_line_len == 0 || BOS_StringStartsWith(current_line, ";")) {
            BOS_StringFree(&current_line);
            current_line = BOS_StringCreate();
            continue;
        }

        // section header
        if(BOS_StringMatches(current_line, "\\[[a-z0-9_]+\\]", BOS_REGEX_IGNORE_CASE)) {
            BOS_IniConfigItem* item = malloc(sizeof(*item));
            item->section = BOS_StringCopy(current_line);
            size_t sec_len = current_line_len;
            BOS_StringRemove(item->section,0, 1);
            --sec_len;
            BOS_StringRemove(item->section,sec_len -1, 1);
            item->key = NULL;
            item->value = NULL;
            item->type = INI_ENTRY_TYPE_HEADER;
            BOS_ListAppend(items, item, BOS_IniConfigItemDestroy);
            BOS_StringFree(&current_line);
            current_line = BOS_StringCreate();
            continue;
        }

        // KVP line
        if(BOS_StringMatches(current_line, "[^=]+=.*", BOS_REGEX_IGNORE_CASE)) {
            bool key = true;
            BOS_IniConfigItem* item = malloc(sizeof(*item));
            item->section = NULL;
            item->key = BOS_StringCreate();
            item->value = BOS_StringCreate();
            item->type = INI_ENTRY_TYPE_KVP;
            for(size_t i = 0; i < current_line_len; i++) {
                uint32_t val = BOS_StringCharAt(current_line, i);
                if(val == '=') { key = false; continue; }
                if(val == ';') break; // reached comment
                
                if(key) BOS_StringAppendChar(item->key, val);
                else BOS_StringAppendChar(item->value, val);
            }
            BOS_StringTrim(item->key);
            BOS_StringTrim(item->value);
            BOS_ListAppend(items, item, BOS_IniConfigItemDestroy);
            BOS_StringFree(&current_line);
            current_line = BOS_StringCreate();
            continue;
        }
        // an invalid line is here - ignore it
        BOS_StringFree(&current_line);
        current_line = BOS_StringCreate();
    }
    BOS_StringFree(&current_line);
    // remove the dummy initial entry
    BOS_ListRemoveFront(items);
}

void BOS_IniConfigRead_Raw(const char* input, BOS_IniObject** items) {
    BOS_AUTO_STRING input_s = BOS_StringInitFromRaw(input);
    BOS_IniConfigRead(input_s, items);
}

void BOS_IniConfigGetSectionStart(const BOS_IniObject* items, BOS_IniObject** section_ptr, const BOS_StringUTF8* name) {
    if(!section_ptr) return;
    if(!items) { *section_ptr = NULL; return; }
    
    BOS_IniObject* first = (BOS_IniObject*)items;
    while(first) {
        BOS_IniConfigItem* itm = (BOS_IniConfigItem*) first->data;
        if(itm->type == INI_ENTRY_TYPE_HEADER) {
            if(BOS_StringEquals(itm->section, name)) {
                *section_ptr = first;
                return;
            }
        }
        first = first->next;
    }
}

void BOS_IniConfigGetSectionStart_Raw(const BOS_IniObject* items, BOS_IniObject** section_ptr, const char* name) {
    BOS_AUTO_STRING name_s = BOS_StringInitFromRaw(name);
    BOS_IniConfigGetSectionStart(items, section_ptr, name_s);
}

void BOS_IniConfigGetSection(const BOS_IniObject* items, BOS_IniObject** section_start, BOS_IniObject** section_end, const BOS_StringUTF8* name) {
    if(!section_start || !section_end) return;
    if(!items) { *section_start = NULL; *section_end = NULL; return; }
    BOS_IniConfigGetSectionStart(items, section_start, name);
    if(*section_start == NULL) { // section not found
        *section_end = NULL;
        return;
    }
    *section_end = *section_start;
    if((*section_start)->next == NULL) { return; }
    BOS_IniObject* section_start_cur = (*section_start)->next;
    while(section_start_cur) {
        BOS_IniConfigItem* itm = BOS_IniConfigItemAt(section_start_cur);
        if(itm->type == INI_ENTRY_TYPE_KVP) {
            *section_end = section_start_cur;
        } else {
            break;
        }
        section_start_cur = section_start_cur->next;
    }
}

void BOS_IniConfigGetSection_Raw(const BOS_IniObject* items, BOS_IniObject** section_start, BOS_IniObject** section_end, const char* name) {
    BOS_AUTO_STRING name_s = BOS_StringInitFromRaw(name);
    BOS_IniConfigGetSection(items, section_start, section_end, name_s);
}

void BOS_IniConfigGetSectionIterate(const BOS_IniObject* section_start, const BOS_IniObject* section_end, BOS_IniSectionIteratorFn func, void* user_obj) {
    if(!section_start || !section_end) return;
    if(section_start == section_end) return;
    BOS_IniObject* section_start_iter = (BOS_IniObject*)section_start;
    while(true) {
        BOS_IniConfigItem* curr_item = BOS_IniConfigItemAt(section_start_iter);
        if(!func(curr_item, user_obj)) break; // false stops the iteration
        if(section_start_iter->next == NULL) break;
        if(section_start_iter == section_end) break;
        section_start_iter = BOS_IniConfigNextItem(section_start_iter);
    }
}

struct BOS_IniConfigItemGetKVP__IterFn_Obj {
    BOS_IniConfigItem** target_item;
    const BOS_StringUTF8* key;
};

static bool BOS_IniConfigItemGetKVP__IterFn(BOS_IniConfigItem* item, void* val) {
    struct BOS_IniConfigItemGetKVP__IterFn_Obj* passed_obj = (struct BOS_IniConfigItemGetKVP__IterFn_Obj*) val;
    if(BOS_StringEquals(item->key, passed_obj->key)) {
        *(passed_obj->target_item) = item;
        return false;
    }
    return true;
}

void BOS_IniConfigItemGetKVP(const BOS_IniObject* items, const BOS_StringUTF8* section, const BOS_StringUTF8* key, BOS_IniConfigItem** item) {
    if(!items || !section || !key || !item) return;

    BOS_IniObject* sec_start = NULL;
    BOS_IniObject* sec_end = NULL;
    BOS_IniConfigGetSection(items, &sec_start, &sec_end, section);
    if(sec_start == NULL || sec_end == NULL) return;
    struct BOS_IniConfigItemGetKVP__IterFn_Obj obj;
    obj.key = key;
    obj.target_item = item;
    BOS_IniConfigGetSectionIterate(sec_start, sec_end, BOS_IniConfigItemGetKVP__IterFn, (void*)&obj);
}

void BOS_IniConfigItemGetKVP_Raw(const BOS_IniObject* items, const char* section, const char* key, BOS_IniConfigItem** item) {
    BOS_AUTO_STRING sec = BOS_StringInitFromRaw(section);
    BOS_AUTO_STRING k = BOS_StringInitFromRaw(key);
    BOS_IniConfigItemGetKVP(items, sec, k, item);
}

BOS_IniConfigItem* BOS_IniConfigItemAt(const BOS_IniObject* item) {
    if(!item) return NULL;
    return item->data;
}

BOS_IniObject* BOS_IniConfigNextItem(const BOS_IniObject* item) {
    if(!item) return NULL;
    return item->next;
}

void BOS_IniConfigItemObtain(const BOS_IniObject* item, BOS_IniConfigItem** result) {
    if(!item) return;
    if(!result) return;
    *result = item->data;
}

void BOS_IniConfigItemObjectFree(BOS_IniObject** item) {
    BOS_ListFree(item);
}