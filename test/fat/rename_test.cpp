// kernel::fs::rename: renaming in place, moving, replacing, and what it refuses.
#include "volume.h"
#include "fakes.h"

namespace fs = kernel::fs;

TEST(rename_short_to_long_and_back) {
    Volume v;
    CHECK_EQ(v.put("/OLD.TXT", "body"), 0);
    CHECK_EQ(fs::rename("/OLD.TXT", "/A much longer name now.txt"), 0);
    CHECK(v.names("/") == std::vector<std::string>{ "A much longer name now.txt" });
    CHECK_EQ(v.get("/A much longer name now.txt"), "body");
    CHECK_EQ(fs::rename("/A much longer name now.txt", "/new.txt"), 0);
    CHECK(v.names("/") == std::vector<std::string>{ "new.txt" });
    CHECK(v.fsck_clean());
}

TEST(rename_keeps_contents_size_and_date) {
    Volume v;
    test::set_clock({ 2025, 6, 7, 8, 9, 10, 0 });
    CHECK_EQ(v.put("/data.bin", std::string(5000, 'd')), 0);
    uint16_t cluster = v.details("/data.bin").first_cluster;
    test::set_clock({ 2026, 1, 2, 3, 4, 6, 0 });
    CHECK_EQ(fs::rename("/data.bin", "/Data with a long name.bin"), 0);
    fs::FileInfo after = v.info("/Data with a long name.bin");
    CHECK_EQ(after.size, 5000u);
    CHECK_EQ(v.details("/Data with a long name.bin").first_cluster, cluster);
    CHECK_EQ(after.modified.year, 2025);
    CHECK_EQ(after.modified.month, 6);
    CHECK_EQ(after.modified.second, 10);
    CHECK_EQ(v.get("/Data with a long name.bin"), std::string(5000, 'd'));
}

TEST(rename_changes_only_the_case) {
    Volume v;
    CHECK_EQ(v.put("/readme.txt"), 0);
    CHECK_EQ(fs::rename("/readme.txt", "/ReadMe.txt"), 0);
    CHECK(v.names("/") == std::vector<std::string>{ "ReadMe.txt" });
    CHECK_EQ(fs::rename("/ReadMe.txt", "/README.TXT"), 0);
    CHECK(v.names("/") == std::vector<std::string>{ "README.TXT" });
    CHECK(v.fsck_clean());
}

TEST(rename_to_the_same_name_does_nothing) {
    Volume v;
    CHECK_EQ(v.put("/Same name.txt"), 0);
    fs::FileInfo before = v.info("/Same name.txt");
    CHECK_EQ(fs::rename("/Same name.txt", "/Same name.txt"), 0);
    fs::FileInfo after = v.info("/Same name.txt");
    CHECK_EQ(after.id, before.id);      // the same entry, not a new one
}

TEST(rename_replaces_a_file_and_frees_its_clusters) {
    Volume v;
    CHECK_EQ(v.put("/source.txt", "new contents"), 0);
    CHECK_EQ(v.put("/target.txt", std::string(3000, 't')), 0);   // 6 clusters
    uint32_t used = v.used_clusters();
    CHECK_EQ(fs::rename("/source.txt", "/target.txt"), 0);
    CHECK(v.names("/") == std::vector<std::string>{ "target.txt" });
    CHECK_EQ(v.get("/target.txt"), "new contents");
    CHECK_EQ(v.used_clusters(), used - 6);
    CHECK(v.fsck_clean());
}

TEST(rename_moves_a_file_to_another_folder) {
    Volume v;
    REQUIRE(fs::make_directory("/Projects") == 0);
    CHECK_EQ(v.put("/notes.txt", "n"), 0);
    CHECK_EQ(fs::rename("/notes.txt", "/Projects/Moved into projects.txt"), 0);
    CHECK(v.names("/") == std::vector<std::string>{ "Projects" });
    CHECK_EQ(v.get("/Projects/Moved into projects.txt"), "n");
    CHECK(v.fsck_clean());
}

TEST(rename_moves_a_folder_and_fixes_its_parent_link) {
    Volume v;
    REQUIRE(fs::make_directory("/Projects") == 0);
    REQUIRE(fs::make_directory("/Projects/Deep nested folder") == 0);
    CHECK_EQ(v.put("/Projects/Deep nested folder/file.txt", "deep"), 0);
    REQUIRE(fs::make_directory("/Archive") == 0);
    CHECK_EQ(fs::rename("/Projects/Deep nested folder", "/Archive/Deep nested folder (2025)"), 0);
    CHECK_EQ(v.get("/Archive/Deep nested folder (2025)/file.txt"), "deep");
    CHECK(v.names("/Projects").empty());
    CHECK_EQ(v.details("/Archive/Deep nested folder (2025)/..").first_cluster, v.details("/Archive").first_cluster);
    // And back to the root, where ".." holds cluster 0.
    CHECK_EQ(fs::rename("/Archive/Deep nested folder (2025)", "/Top"), 0);
    CHECK_EQ(v.details("/Top/..").first_cluster, 0);
    CHECK(v.fsck_clean());
}

TEST(rename_refuses_a_folder_into_itself) {
    Volume v;
    REQUIRE(fs::make_directory("/Archive") == 0);
    REQUIRE(fs::make_directory("/Archive/Inner") == 0);
    CHECK_EQ(fs::rename("/Archive", "/Archive/x"), -BOS_EINVAL);
    CHECK_EQ(fs::rename("/Archive", "/Archive/Inner/x"), -BOS_EINVAL);
    CHECK_EQ(fs::rename("/Archive", "/Archive"), 0);
}

TEST(rename_refuses_to_replace_folders) {
    Volume v;
    REQUIRE(fs::make_directory("/Folder") == 0);
    REQUIRE(fs::make_directory("/Other folder") == 0);
    CHECK_EQ(v.put("/file.txt"), 0);
    CHECK_EQ(fs::rename("/Folder", "/file.txt"), -BOS_ENOTDIR);
    CHECK_EQ(fs::rename("/file.txt", "/Folder"), -BOS_EISDIR);
    CHECK_EQ(fs::rename("/Folder", "/Other folder"), -BOS_EEXIST);
    CHECK_EQ(v.names("/").size(), 3u);
}

TEST(rename_refuses_bad_sources_and_targets) {
    Volume v;
    REQUIRE(fs::make_directory("/Folder") == 0);
    CHECK_EQ(v.put("/file.txt"), 0);
    CHECK_EQ(fs::rename("/", "/x"), -BOS_EINVAL);
    CHECK_EQ(fs::rename("/Folder/.", "/x"), -BOS_EINVAL);
    CHECK_EQ(fs::rename("/Folder/..", "/x"), -BOS_EINVAL);
    CHECK_EQ(fs::rename("/missing.txt", "/x"), -BOS_ENOENT);
    CHECK_EQ(fs::rename("/file.txt", "/bad?name"), -BOS_EINVAL);
    CHECK_EQ(fs::rename("/file.txt", "/No folder/x.txt"), -BOS_ENOENT);
    CHECK(v.names("/") == (std::vector<std::string>{ "Folder", "file.txt" }));
}
