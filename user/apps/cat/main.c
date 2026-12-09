// Prints files from the disk: cat readme.txt
#include <stdio.h>

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("usage: cat <file>...\n");
        return 1;
    }
    for (int i = 1; i < argc; i++) {
        FILE* f = fopen(argv[i], "r");
        if (!f) {
            perror(argv[i]);
            return 1;
        }
        char buffer[256];
        size_t n;
        while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0)
            fwrite(buffer, 1, n, stdout);
        fclose(f);
    }
    return 0;
}
