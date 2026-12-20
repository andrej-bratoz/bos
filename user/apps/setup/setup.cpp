#include <stdio.h>
#include <bos.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>

#include <platform.h>

int main(void) {
    printf("Wecome to the BinkOS setup\n");
    platform::EnsurePath("/sys/install");
    platform::FileStringWriter fs("/sys/install/log1.log");
    if(!fs.open()) {
        printf("File %s cannot be opened for writing\n", "/sys/install/log-1.log");
        return -1;
    }
    fs.append_line("============ BinkOS Setup Start ============");
    fs.append_line("creating directory tree");

    platform::File::copy("CAT.ELF", "/sys/cat.elf");
}