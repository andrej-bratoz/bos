#include <stdio.h>
#include <bos.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>

#include <platform.h>
#include <sys/ini.h>
#include <sys/utf8-string.h>


int main(void) {
    //printf("Wecome to the BinkOS setup\n");
    
    platform::File f("setup.dat");
    platform::Buffer b;
    f.read(b);
    BOS_StringUTF8* setup_dat = BOS_StringInitFromRaw((const char*)b.raw());

    BOS_AUTO_INI_OBJ sd = NULL;
    BOS_IniConfigRead(setup_dat, &sd);
    BOS_IniConfigItem* text = NULL;
    BOS_IniConfigItemGetKVP_Raw(sd, "TR_P1", "TEXT_WELCOME", &text);
    printf("%s\n", BOS_StringRaw(text->value));

    printf("PING 1\n");
    platform::EnsurePath("/sys/install");
     printf("PING 2\n");
    platform::FileStringWriter fs("/sys/install/log1.log");
    if(!fs.open()) {
        printf("File %s cannot be opened for writing\n", "/sys/install/log-1.log");
        return -1;
    }
    fs.append_line("============ BinkOS Setup Start ============");
    fs.append_line("creating directory tree");

    printf("....\n");

    platform::File::copy("cat.exe", "/sys/cat.exe");


    printf("....2\n");
    return 0;
}