/* What BOS_SYS_FILE_INFO and BOS_SYS_READ_DIR return. Plain C. */
#pragma once
#include <stdint.h>
#include <bos/date.h>

struct bos_file_info {
    char     name[256];         /* "Hello world.exe", UTF-8, as it was created; "." and ".." in folders */
    uint8_t  directory;         /* 1 = a folder */
    uint8_t  read_only;
    uint8_t  reserved[6];       /* so that size starts on a multiple of 8 */
    uint64_t size;              /* bytes; 0 for folders */
    struct bos_date modified;   /* year 0 = unknown */
};
