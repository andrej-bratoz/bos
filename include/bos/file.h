/* What BOS_SYS_FILE_INFO and BOS_SYS_READ_DIR return. Plain C. */
#pragma once
#include <stdint.h>
#include <bos/date.h>

struct bos_file_info {
    char     name[13];          /* "HELLO.ELF", upper case 8.3; "." and ".." in folders */
    uint8_t  directory;         /* 1 = a folder */
    uint8_t  read_only;
    uint8_t  reserved[3];
    uint32_t size;              /* bytes; 0 for folders */
    struct bos_date modified;   /* year 0 = unknown */
};
