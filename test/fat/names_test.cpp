// Short and long (VFAT) names: reading, creating, aliases, removing.
#include "volume.h"
#include <unistd.h>

using kernel::fs::FileInfo;
namespace fs = kernel::fs;

TEST(short_names_keep_their_case) {
    Volume v;
    CHECK_EQ(v.put("/readme.txt"), 0);
    CHECK_EQ(v.put("/UPPER.TXT"), 0);
    CHECK_EQ(v.put("/ok.TXT"), 0);
    CHECK_EQ(v.info("/README.TXT").name, "readme.txt");
    CHECK_EQ(v.short_name("/readme.txt"), "README.TXT");
    CHECK_EQ(v.info("/upper.txt").name, "UPPER.TXT");
    CHECK_EQ(v.info("/ok.txt").name, "ok.TXT");
    CHECK(v.fsck_clean());
}

TEST(mixed_case_short_name_gets_a_long_name) {
    Volume v;
    CHECK_EQ(v.put("/Notes2.TXT"), 0);
    CHECK_EQ(v.info("/notes2.txt").name, "Notes2.TXT");
    CHECK_EQ(v.short_name("/notes2.txt"), "NOTES2.TXT");    // no ~1: the upper case name is free
}

TEST(long_name_round_trip) {
    Volume v;
    CHECK_EQ(v.put("/A really long file name for testing.txt", "hello"), 0);
    CHECK_EQ(v.get("/A really long file name for testing.txt"), "hello");
    CHECK_EQ(v.get("/a REALLY long FILE name for testing.TXT"), "hello");
    CHECK_EQ(v.get("/AREALL~1.TXT"), "hello");
    CHECK_EQ(v.info("/AREALL~1.TXT").name, "A really long file name for testing.txt");
    CHECK(v.fsck_clean());
}

TEST(aliases_count_up_and_shorten) {
    Volume v;
    for (int i = 1; i <= 12; i++)
        CHECK_EQ(v.put("/Quarterly report number " + std::to_string(i) + ".txt"), 0);
    CHECK_EQ(v.short_name("/Quarterly report number 1.txt"), "QUARTE~1.TXT");
    CHECK_EQ(v.short_name("/Quarterly report number 9.txt"), "QUARTE~9.TXT");
    CHECK_EQ(v.short_name("/Quarterly report number 10.txt"), "QUART~10.TXT");
    CHECK_EQ(v.short_name("/Quarterly report number 12.txt"), "QUART~12.TXT");
    CHECK(v.fsck_clean());
}

TEST(alias_of_an_existing_file_opens_that_file) {
    Volume v;
    CHECK_EQ(v.put("/Quarterly report.txt", "old"), 0);
    CHECK_EQ(v.put("/QUARTE~1.TXT", "new"), 0);
    CHECK_EQ(v.get("/Quarterly report.txt"), "new");
    CHECK_EQ(v.names("/").size(), 1u);
}

TEST(aliases_of_unusual_names) {
    Volume v;
    CHECK_EQ(v.put("/.bashrc"), 0);
    CHECK_EQ(v.put("/a+b;c=d[1].tar.gz"), 0);
    CHECK_EQ(v.put("/Ünïcødé 日本語.md"), 0);
    CHECK_EQ(v.put("/   .txt"), 0);
    CHECK_EQ(v.short_name("/.bashrc"), "BASHRC~1");
    CHECK_EQ(v.short_name("/a+b;c=d[1].tar.gz"), "A_B_C_~1.GZ");
    CHECK_EQ(v.short_name("/Ünïcødé 日本語.md"), "_N_C_D~1.MD");
    CHECK_EQ(v.short_name("/   .txt"), "_~1.TXT");
    CHECK(v.fsck_clean());
}

TEST(unicode_and_surrogate_pairs_round_trip) {
    Volume v;
    const std::string name = "Ünïcødé 日本語 🎉.md";   // 🎉 is two UTF-16 units
    CHECK_EQ(v.put("/" + name, "party"), 0);
    std::vector<std::string> names = v.names("/");
    REQUIRE(names.size() == 1);
    CHECK_EQ(names[0], name);
    CHECK_EQ(v.get("/" + name), "party");
    CHECK(v.fsck_clean());
}

TEST(longest_name_is_255_bytes) {
    Volume v;
    std::string longest = repeat('x', 251) + ".txt";
    CHECK_EQ(v.put("/" + longest, "long"), 0);
    CHECK_EQ(v.names("/").at(0), longest);
    CHECK_EQ(v.put("/" + repeat('y', 252) + ".txt"), -BOS_EINVAL);
    CHECK(v.fsck_clean());
}

TEST(stale_long_name_is_ignored) {
    // DOS knows nothing of long names: renaming a file there changes only the
    // short entry and leaves the old long name in front of it. The checksum in
    // the long name no longer matches, so the short name must win.
    Volume v;
    CHECK_EQ(v.put("/A long name.txt", "x"), 0);
    fs::Fat16Details d = v.details("/A long name.txt");
    v.flush();
    memcpy(&v.image[d.entry_sector * v.sector_size + d.entry_index * 32], "RENAMED TXT", 11);
    v.remount();                // forget what the cache holds
    fs::FileInfo f;
    CHECK(v.names("/") == std::vector<std::string>{ "RENAMED.TXT" });
    CHECK_EQ(v.get("/renamed.txt"), "x");
    CHECK_EQ(fs::find("/A long name.txt", &f), -BOS_ENOENT);
}

TEST(invalid_names_are_refused) {
    Volume v;
    for (const char* bad : { "/bad?.txt", "/a*b", "/x:y", "/l<r>", "/p|q", "/quote\"d",
                             "/trailing.", "/trailing ", "/ctrl\x01.txt", "/\xff\xfe.txt",
                             "/\xc0\xaf.txt" /* overlong '/' */, "/.", "/.." })
        CHECK_EQ(v.put(bad), -BOS_EINVAL);
    CHECK(v.names("/").empty());
}

TEST(directory_grows_across_clusters) {
    Volume v;                                   // 16 entries per cluster
    REQUIRE(fs::make_directory("/Lots of files") == 0);
    for (int i = 0; i < 60; i++)
        CHECK_EQ(v.put("/Lots of files/A long name that needs three parts " + std::to_string(i)), 0);
    std::vector<std::string> names = v.names("/Lots of files");
    CHECK_EQ(names.size(), 60u);
    CHECK_EQ(names.back(), "A long name that needs three parts 59");
    CHECK(v.fsck_clean());
}

TEST(nested_long_folder_names) {
    Volume v;
    REQUIRE(fs::make_directory("/My Documents") == 0);
    REQUIRE(fs::make_directory("/My Documents/Sub folder with long name") == 0);
    CHECK_EQ(v.put("/my documents/SUB FOLDER WITH LONG NAME/deep file.bin", "deep"), 0);
    CHECK_EQ(v.get("/MYDOCU~1/SUBFOL~1/DEEPFI~1.BIN"), "deep");
    CHECK_EQ(fs::make_directory("/My Documents"), -BOS_EEXIST);
    CHECK(v.fsck_clean());
}

TEST(remove_frees_long_name_entries_for_reuse) {
    Volume v;
    for (int i = 0; i < 5; i++)
        CHECK_EQ(v.put("/Report number " + std::to_string(i) + ".txt"), 0);
    CHECK_EQ(fs::remove("/Report number 2.txt"), 0);
    CHECK_EQ(v.put("/A fresh long name.txt"), 0);
    // It takes the place the removed one had.
    std::vector<std::string> expected = { "Report number 0.txt", "Report number 1.txt",
                                          "A fresh long name.txt", "Report number 3.txt",
                                          "Report number 4.txt" };
    CHECK(v.names("/") == expected);
    CHECK(v.fsck_clean());
}

TEST(folder_with_only_a_dotfile_is_not_empty) {
    Volume v;
    REQUIRE(fs::make_directory("/Dot only") == 0);
    CHECK_EQ(v.put("/Dot only/.hidden config"), 0);
    CHECK_EQ(fs::remove("/Dot only"), -BOS_ENOTEMPTY);
    CHECK_EQ(fs::remove("/Dot only/."), -BOS_EINVAL);
    CHECK_EQ(fs::remove("/Dot only/.hidden config"), 0);
    CHECK_EQ(fs::remove("/Dot only"), 0);
    CHECK(v.fsck_clean());
}

TEST(full_root_directory) {
    Volume v;                                   // 512 entries; these take 5 each
    int created = 0;
    while (v.put("/Root entry with a fairly long name " + std::to_string(created) + ".txt") == 0)
        created++;
    CHECK_EQ(created, 102);
    CHECK_EQ(v.put("/One more with a long name.txt"), -BOS_ENOSPC);
    CHECK_EQ(v.put("/SHORT.TXT"), 0);           // one entry is still free
    CHECK(v.fsck_clean());
}

TEST(reads_names_that_mtools_writes) {
    Volume v(4);
    REQUIRE(v.mtools("mmd", "'::/Some Folder'"));
    char file[] = "/tmp/bos-fat-src-XXXXXX";
    int fd = mkstemp(file);
    REQUIRE(fd >= 0);
    REQUIRE(write(fd, "hi", 2) == 2);
    close(fd);
    std::string src = std::string("'") + file + "'";
    bool ok = v.mtools("mcopy", src + " '::/A really long file name for testing.txt'") &&
              v.mtools("mcopy", src + " '::/readme.txt'") &&
              v.mtools("mcopy", src + " '::/Some Folder/Ünïcødé 日本語.md'");
    unlink(file);
    REQUIRE(ok);
    CHECK_EQ(v.get("/A really long file name for testing.txt"), "hi");
    CHECK_EQ(v.info("/readme.txt").name, "readme.txt");
    CHECK_EQ(v.names("/Some Folder").at(0), "Ünïcødé 日本語.md");
}

TEST(mtools_reads_names_we_write) {
    Volume v;
    CHECK_EQ(v.put("/Written by BOS with a long name.txt", "bos"), 0);
    CHECK(v.mtools("mtype", "'::/Written by BOS with a long name.txt'"));
    CHECK(!v.mtools("mtype", "'::/No such file.txt'"));   // the check can fail
}

TEST(sectors_of_4096_bytes) {
    // Disks with 4 KiB sectors ("4Kn") get FAT volumes with sectors of that size.
    Volume v(1, 8192, 4096);
    CHECK_EQ(v.put("/A long name for a big sector.txt", std::string(10000, 'z')), 0);
    CHECK_EQ(fs::make_directory("/folder"), 0);
    for (int i = 0; i < 200; i++)          // more entries than one 4 KiB sector holds
        CHECK_EQ(v.put("/folder/file number " + std::to_string(i)), 0);
    CHECK_EQ(v.get("/A long name for a big sector.txt"), std::string(10000, 'z'));
    CHECK_EQ(v.names("/folder").size(), 200u);
    CHECK_EQ(v.short_name("/folder/file number 0"), "FILENU~1");
    CHECK(v.fsck_clean());
    v.remount();
    CHECK_EQ(v.names("/folder").at(199), "file number 199");
}
