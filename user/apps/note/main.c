// Keeps notes in a file: `note buy milk` adds a line, `note` shows them all.
#include <stdio.h>

#define PATH "notes.txt"

static int show(void) {
    FILE* f = fopen(PATH, "r");
    if (!f) {
        printf("No notes yet. Add one with: note <text>\n");
        return 0;
    }
    char line[256];
    while (fgets(line, sizeof(line), f))
        fputs(line, stdout);
    fclose(f);
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2)
        return show();

    FILE* f = fopen(PATH, "a");
    if (!f) {
        perror(PATH);
        return 1;
    }
    for (int i = 1; i < argc; i++)
        fprintf(f, "%s%c", argv[i], i + 1 < argc ? ' ' : '\n');
    if (fclose(f) != 0) {       // writing is buffered, so errors may only show up here
        perror(PATH);
        return 1;
    }
    return 0;
}
