// fs/kVfs: finding the volume of a path, mount points, and the rules it keeps
// for every driver.
#include "test.h"
#include "tree_fs.h"
#include "fs/kVfs.h"
#include "fs/kFat.h"
#include "fs/kRamDisk.h"

namespace fs = kernel::fs;

namespace {
    // A root volume and one mounted as "ext", taken out again at the end.
    struct Tree {
        TreeFs* root = new TreeFs({ { "boot.txt", false, "root file" },
                                    { "docs", true, "" },
                                    { "docs/root.txt", false, "in the root volume" },
                                    { "ext", true, "" } });      // hidden by the mount point
        TreeFs* ext = new TreeFs({ { "docs", true, "" },
                                   { "docs/a.txt", false, "hello from ext" },
                                   { "notes.txt", false, "notes" } });
        Tree() {
            REQUIRE(fs::mount("", root) == 0);
            REQUIRE(fs::mount("ext", ext) == 0);
        }
        ~Tree() {
            for (const char* at : { "", "ext", "two", "a", "b", "c", "d", "e", "f", "g", "h" })
                delete fs::unmount(at);
        }
    };

    std::vector<std::string> names(const char* path) {
        fs::FileInfo dir, entry;
        std::vector<std::string> result;
        if (fs::find(path, &dir) == 0)
            for (uint32_t i = 0; fs::entry_at(dir, i, &entry) == 1; i++)
                result.push_back(entry.name);
        return result;
    }

    std::string contents(const char* path) {
        fs::File f;
        if (fs::open(path, &f))
            return "(can't open)";
        char buffer[256];
        int64_t n = fs::read(&f, buffer, sizeof(buffer));
        return n < 0 ? "(can't read)" : std::string(buffer, (size_t)n);
    }
}

TEST(paths_reach_the_right_volume) {
    Tree t;
    CHECK_EQ(contents("/boot.txt"), "root file");
    CHECK_EQ(contents("/ext/docs/a.txt"), "hello from ext");
    CHECK_EQ(contents("/ext/notes.txt"), "notes");
    CHECK_EQ(contents("/docs/root.txt"), "in the root volume");
}

TEST(drivers_get_clean_relative_paths) {
    Tree t;
    fs::FileInfo info;
    CHECK_EQ(fs::find("\\ext//docs\\a.txt/", &info), 0);
    REQUIRE(!t.ext->paths_seen.empty());
    CHECK_EQ(t.ext->paths_seen.back(), "docs/a.txt");
    CHECK_EQ(fs::find("///", &info), 0);
    CHECK_EQ(t.root->paths_seen.back(), "");
}

TEST(mount_names_ignore_case_but_paths_are_up_to_the_driver) {
    Tree t;
    CHECK_EQ(contents("/EXT/notes.txt"), "notes");
    fs::FileInfo info;
    CHECK_EQ(fs::find("/ext/NOTES.TXT", &info), -BOS_ENOENT);  // TreeFs is case-sensitive
}

TEST(mount_point_is_the_volume_root_by_its_mount_name) {
    Tree t;
    fs::FileInfo info;
    REQUIRE(fs::find("/ext", &info) == 0);
    CHECK(info.directory);
    CHECK_EQ(info.name, "ext");
    CHECK(info.volume == t.ext);
    CHECK(names("/ext") == (std::vector<std::string>{ "docs", "notes.txt" }));
}

TEST(root_lists_mount_points_first) {
    Tree t;
    // The root volume's own "ext" is still listed by it, but /ext is the mounted volume.
    CHECK(names("/") == (std::vector<std::string>{ "ext", "boot.txt", "docs", "ext" }));
    fs::FileInfo dir, first;
    REQUIRE(fs::find("/", &dir) == 0);
    REQUIRE(fs::entry_at(dir, 0, &first) == 1);
    CHECK(first.volume == t.ext);
    CHECK(names("/docs") == std::vector<std::string>{ "root.txt" });
}

TEST(found_files_know_their_volume) {
    Tree t;
    fs::FileInfo a, b, c;
    REQUIRE(fs::find("/ext/docs", &a) == 0);
    REQUIRE(fs::find("\\EXT\\docs\\", &b) == 0);
    REQUIRE(fs::find("/boot.txt", &c) == 0);
    CHECK(a.volume == t.ext);
    CHECK(fs::same_file(a, b));
    CHECK_EQ(a.id, c.id);           // the same id on two volumes...
    CHECK(!fs::same_file(a, c));    // ...isn't the same file
}

TEST(read_only_driver_refuses_changes) {
    Tree t;
    fs::File f;
    CHECK_EQ(fs::create("/ext/new.txt", &f), -BOS_EROFS);
    CHECK_EQ(fs::make_directory("/ext/new"), -BOS_EROFS);
    CHECK_EQ(fs::remove("/ext/notes.txt"), -BOS_EROFS);
    CHECK_EQ(fs::rename("/ext/notes.txt", "/ext/n.txt"), -BOS_EROFS);
    REQUIRE(fs::open("/ext/notes.txt", &f) == 0);
    CHECK_EQ(fs::write(&f, "x", 1), -BOS_EROFS);
}

TEST(volume_roots_cant_be_removed_or_renamed) {
    Tree t;
    fs::File f;
    CHECK_EQ(fs::remove("/ext"), -BOS_EBUSY);
    CHECK_EQ(fs::rename("/ext", "/elsewhere"), -BOS_EBUSY);
    CHECK_EQ(fs::rename("/boot.txt", "/ext"), -BOS_EXDEV);
    CHECK_EQ(fs::rename("/ext/notes.txt", "/ext"), -BOS_EBUSY);
    CHECK_EQ(fs::remove("/"), -BOS_EINVAL);
    CHECK_EQ(fs::rename("/", "/x"), -BOS_EINVAL);
    CHECK_EQ(fs::make_directory("/ext"), -BOS_EEXIST);
    CHECK_EQ(fs::create("/ext", &f), -BOS_EISDIR);
    CHECK_EQ(fs::open("/ext", &f), -BOS_EISDIR);
}

TEST(rename_between_volumes_is_refused) {
    Tree t;
    t.root->paths_seen.clear();
    t.ext->paths_seen.clear();
    CHECK_EQ(fs::rename("/boot.txt", "/ext/boot.txt"), -BOS_EXDEV);
    CHECK_EQ(fs::rename("/ext/notes.txt", "/notes.txt"), -BOS_EXDEV);
    CHECK(t.root->paths_seen.empty() && t.ext->paths_seen.empty());    // no driver was asked
}

TEST(mount_rules) {
    Tree t;
    TreeFs other({});
    CHECK_EQ(fs::mount("", &other), -BOS_EEXIST);
    CHECK_EQ(fs::mount("EXT", &other), -BOS_EEXIST);
    CHECK_EQ(fs::mount("a/b", &other), -BOS_EINVAL);
    CHECK_EQ(fs::mount("a\\b", &other), -BOS_EINVAL);
    CHECK_EQ(fs::mount(std::string(40, 'x').c_str(), &other), -BOS_EINVAL);
    CHECK_EQ(fs::mount("two", nullptr), -BOS_EINVAL);
    // Eight places: the root and "ext" take two.
    for (const char* at : { "a", "b", "c", "d", "e", "f" })
        CHECK_EQ(fs::mount(at, new TreeFs({})), 0);
    CHECK_EQ(fs::mount("g", &other), -BOS_ENOSPC);
}

TEST(unmount_takes_the_volume_out) {
    Tree t;
    fs::FileInfo info;
    CHECK(fs::unmount("ext") == t.ext);
    CHECK(fs::unmount("ext") == nullptr);
    CHECK_EQ(fs::find("/ext/notes.txt", &info), -BOS_ENOENT);   // now the root volume's "ext"
    CHECK(names("/") == (std::vector<std::string>{ "boot.txt", "docs", "ext" }));
    delete t.ext;
    t.ext = nullptr;
}

TEST(nothing_mounted) {
    fs::FileInfo info;
    fs::File f;
    CHECK_EQ(fs::find("/anything", &info), -BOS_ENOENT);
    CHECK_EQ(fs::find("/", &info), -BOS_ENOENT);
    CHECK_EQ(fs::open("/a.txt", &f), -BOS_ENOENT);
    CHECK_EQ(fs::flush(), 0);
}

TEST(flush_reaches_every_volume_and_reports_the_first_error) {
    Tree t;
    t.ext->flush_result = -BOS_EIO;
    CHECK_EQ(fs::flush(), -BOS_EIO);
    CHECK_EQ(t.root->flushes, 1);
    CHECK_EQ(t.ext->flushes, 1);
}

TEST(probe_finds_no_driver_for_an_empty_disk) {
    std::vector<uint8_t> zeros(1024 * 1024);
    fs::RamDisk disk(zeros.data(), zeros.size());
    CHECK(fs::probe(disk) == nullptr);
    CHECK(!fs::mount_device(disk, "blank"));
    fs::FileInfo info;
    CHECK_EQ(fs::find("/blank", &info), -BOS_ENOENT);
}

TEST(drivers_are_only_called_with_the_lock_held) {
    Tree t;
    fs::File f;
    fs::FileInfo info;
    CHECK_EQ(contents("/ext/docs/a.txt"), "hello from ext");
    CHECK(names("/").size() == 4);
    REQUIRE(fs::open("/boot.txt", &f) == 0);
    CHECK_EQ(fs::seek_end(&f), 0);
    CHECK_EQ(fs::find("/ext/missing", &info), -BOS_ENOENT);
    CHECK_EQ(fs::flush(), 0);
    CHECK_EQ(t.root->unlocked_calls + t.ext->unlocked_calls, 0);
    CHECK_EQ(test::held_mutexes(), 0);      // and let go, errors included
}
