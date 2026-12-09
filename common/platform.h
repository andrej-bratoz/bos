#pragma once
#include <stddef.h>
#include <stdio.h>
#include "base/String.h"

#define mangle_name(x, y) x ## y
#define mangle_name2(x, y) mangle_name(x,y)
#define mangle_name_line(x) mangle_name2(x, __LINE__)
#define defer( code ) struct mangle_name_line(x) { mangle_name_line(x)::~mangle_name_line(x)() { [&](){ code };  } } mangle_name_line(x) mangle_name_line(__defer__);

// What code in common/ needs from the side it is compiled into. Implemented in
// kernel/lib/kPlatform.cpp and user/libcommon/platform.cpp.
namespace platform {
    void* alloc_zeroed(size_t size);    // nullptr if there is no memory
    void  free(void* p);                // nullptr is fine
    [[noreturn]] void fatal(const char* message);

    bool EnsurePath(const kstd::string& path);
    struct FileStringWriter {
        FileStringWriter(const kstd::string& filename);
        bool open();
        void append_line(const kstd::string& line);
        void append(const kstd::string& text);
        ~FileStringWriter();

        private:
        FILE* m_file = NULL;
        kstd::string m_filename;
    };

    struct Buffer {
        Buffer();
        Buffer(uint32_t size);
        Buffer(const Buffer& b);
        Buffer(Buffer&& b);
        ~Buffer();

        bool increase(uint32_t size);
        bool append(void* data, uint32_t size);
        void* raw() const;
        uint32_t size() const;
        
        private:
        uint32_t m_buffer_size = 0;
        void* m_buffer = NULL;
    };

    
    struct File {
        File(const kstd::string& path);
        bool exists() const;
        bool write(const Buffer& b) const;
        bool read(Buffer& b) const;
        inline static bool copy(const kstd::string& source, const kstd::string& dest) {
            File f1(source);
            File f2(dest);
            Buffer b;
            if(!f1.read(b)) return false;
            if(!f2.write(b)) return false;
            return true;
        }

        private: 
        kstd::string m_path;
    };
    
}
