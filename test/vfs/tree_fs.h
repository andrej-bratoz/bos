// A read-only filesystem from a fixed list of paths: the least a driver must do.
// It keeps every write operation fs::FileSystem gives it, so those are -BOS_EROFS.
#pragma once
#include "fs/kFileSystem.h"
#include "fakes.h"
#include <cstring>
#include <string>
#include <vector>

class TreeFs final : public kernel::fs::FileSystem {
public:
    struct Node {
        std::string path;               // "docs/a.txt"; a folder has contents ""
        bool        directory;
        std::string contents;
    };

    explicit TreeFs(std::vector<Node> nodes) : m_nodes(std::move(nodes)) {}

    const char* type() const override { return "tree"; }

    // Every path a call got, to see what the VFS passes on.
    std::vector<std::string> paths_seen;
    // Calls that came without the VFS holding its lock.
    int unlocked_calls = 0;
    int flush_result = 0;
    int flushes = 0;

    int find(const char* path, kernel::fs::FileInfo* out) override {
        check_locked();
        paths_seen.push_back(path);
        if (!*path) {                   // the root: id 0
            *out = kernel::fs::FileInfo{};
            out->directory = true;
            return 0;
        }
        for (size_t i = 0; i < m_nodes.size(); i++)
            if (m_nodes[i].path == path) {      // names are case-sensitive here
                describe(i, out);
                return 0;
            }
        return -BOS_ENOENT;
    }

    int entry_at(const kernel::fs::FileInfo& directory, uint32_t index, kernel::fs::FileInfo* out) override {
        check_locked();
        std::string parent = directory.id ? m_nodes[directory.id - 1].path + "/" : "";
        for (size_t i = 0; i < m_nodes.size(); i++) {
            const std::string& p = m_nodes[i].path;
            bool child = p.compare(0, parent.size(), parent) == 0 && p.find('/', parent.size()) == std::string::npos;
            if (child && index-- == 0) {
                describe(i, out);
                return 1;
            }
        }
        return 0;
    }

    int open(const char* path, kernel::fs::File* out) override {
        int error = find(path, &out->info);
        if (error)
            return error;
        if (out->info.directory)
            return -BOS_EISDIR;
        out->position = 0;
        return 0;
    }

    int64_t read(kernel::fs::File* file, void* out, size_t size) override {
        check_locked();
        const std::string& data = m_nodes[file->info.id - 1].contents;
        size_t n = file->position < data.size() ? data.size() - file->position : 0;
        if (n > size)
            n = size;
        memcpy(out, data.data() + file->position, n);
        file->position += n;
        return (int64_t)n;
    }

    int seek_end(kernel::fs::File* file) override {
        check_locked();
        file->position = file->info.size;
        return 0;
    }

    int flush() override {
        check_locked();
        flushes++;
        return flush_result;
    }

private:
    void check_locked() { unlocked_calls += test::held_mutexes() == 0; }

    void describe(size_t i, kernel::fs::FileInfo* out) const {
        const Node& n = m_nodes[i];
        *out = kernel::fs::FileInfo{};
        std::string name = n.path.substr(n.path.rfind('/') == std::string::npos ? 0 : n.path.rfind('/') + 1);
        strcpy(out->name, name.c_str());
        out->directory = n.directory;
        out->size = n.contents.size();
        out->id = i + 1;                // 0 is the root
    }

    std::vector<Node> m_nodes;
};
