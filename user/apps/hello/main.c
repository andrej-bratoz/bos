#include <stdio.h>
#include <string.h>

int main(int argc, char** argv) {
    printf("Hello from ring 3!\n");
    for (int i = 0; i < argc; i++)
        printf("argv[%d] = \"%s\"\n", i, argv[i]);

    char name[64];
    printf("What's your name? ");
    if (!fgets(name, sizeof(name), stdin))
        return 1;
    name[strlen(name) - 1] = '\0';      // the newline
    printf("Nice to meet you, %s.\n", name);
    return 0;
}
