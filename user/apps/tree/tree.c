#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>

#define VERSION_MAJOR 0
#define VERSION_MINOR  1
#define REVISION 

void walk(DIR* root_dir, int index);
#define TAB "   "


int file_size_in_bytes(const char* path) {
    struct stat st;
    if (stat(path, &st) == 0)
        return st.st_size;
    return -1;
}

void print_offset(int index) {
    for(int i = 0; i < index; i++) {
        printf("%s", TAB);
    }
}

void walk(DIR* root_dir, int index) {
    struct dirent* e = NULL;
    while((e = readdir(root_dir))) {
        if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if(e->d_type == DT_DIR) {
            DIR* d = opendir(e->d_name);
            if(d) {
                print_offset(index);
                printf("|- %s\n", e->d_name);
                walk(d, index +1);
                closedir(d);
            }
        } else {
            print_offset(index);
            printf("|- %s (%d B)\n", e->d_name, file_size_in_bytes(e->d_path));
        }
    }
}

int main(int argc, char** argv) {
    char path[256];
    char line[2048];
    memset(line, 0, sizeof(line));
    memset(path,0, sizeof(path));
    if(argc == 1) {
        path[0] = '/';
    } else if(argc == 2) {
        if(!strcmp(argv[1], "-v") || !strcmp(argv[1], "--version")){
            printf("Program: tree.exe\n");
            printf("Version: %d.%d\n", VERSION_MAJOR, VERSION_MINOR);
            printf("Date   : %s %s\n", __DATE__, __TIME__);
            return 0;
        } else if(!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")){
            printf("usage: tree [root path]\n");
            return 0;
        } else {
            strcpy(path, argv[1]);
        }
    } else {
        printf("Usage: %s\n", "tree <ROOT DIR>");
    }
    DIR* root_dir = opendir(path);
    if(!root_dir) {
        printf("Error: '%s' is not a valid root directory\n", path);
        return 1;
    }
    printf("Root path: %s\n", path);
    walk(root_dir, 0);
    closedir(root_dir);


    printf("\n");
}
