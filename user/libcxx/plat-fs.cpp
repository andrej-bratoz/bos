// The user-space side of common/platform.h.
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>

namespace {
    int make_path(const char* path) {
        char part[256];
        size_t length = strlen(path);
        if (length >= sizeof(part)) {
            errno = EINVAL;
            return -1;
        }
        for (size_t i = 1; i <= length; i++) {
            if (path[i] != '/' && path[i] != '\0')
                continue;
            memcpy(part, path, i);          // "/system", then "/system/users", ...
            part[i] = '\0';
            if (mkdir(part, 0) != 0 && errno != EEXIST)
                return -1;
        }
        return 0;
    }
}

namespace platform {
    FileStringWriter::FileStringWriter(const kstd::string& filename) : m_filename(filename) {}
    bool FileStringWriter::open() {
        m_file = fopen(m_filename.c_str(), "w");
        return m_file != NULL;
    }

    void FileStringWriter::append_line(const kstd::string& line) {
        kstd::string full = line;
        full.append("\n");
        fwrite(full.c_str(), 1, full.length(), m_file);
    }

    void FileStringWriter::append(const kstd::string& line) {
        fwrite(line.c_str(), 1, line.length(), m_file);
    }

    FileStringWriter::~FileStringWriter() {
        if(m_file) fclose(m_file);
    }

    //

    bool EnsurePath(const kstd::string& path) {
        kstd::string current_path = path;
        kstd::string last_created_path("");

        for(int i = 0; i < current_path.length(); i++) {
            if(current_path.at(i) != '/') {
                current_path.append(current_path.at(i));
            } else {
                int res = make_path(current_path.c_str());
                if(res != 0) return false;
                last_created_path = current_path;
            }
        }

        if(last_created_path != current_path && last_created_path.length()) {
            return make_path(path.c_str()) == 0;
        }
        return last_created_path.length();
    }

    // 
    File::File(const kstd::string& path) : m_path(path) {}
    bool File::exists() const {
        bool result = false;
        auto f = fopen(m_path.c_str(), "r");
        if(f) {
            result = true;
            fclose(f);
        }
        return result;
    }

    bool File::write(const Buffer& b) const {
        auto f = fopen(m_path.c_str(), "w");
        if(f == nullptr) return false;
        size_t write_b = fwrite(b.raw(), 1, b.size(), f);
        fclose(f);
        return write_b == b.size();
    }

    bool File::read(Buffer& b) const {
        auto f = fopen(m_path.c_str(), "r");
        if(f == nullptr) return false;
        char chunk[128];
        memset(chunk, 0, sizeof(chunk));
        size_t n = 0;
        while((n = fread(chunk, 1, sizeof(chunk), f))) {
            if(n > 0) {
                b.append(chunk, n);
            } else {
                break;
            }
        }
        return true;
    }
}