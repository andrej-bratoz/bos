#pragma once
#include <stddef.h>
#include <stdio.h>
#include "base/String.h"

#define mangle_name(x, y) x ## y
#define mangle_name2(x, y) mangle_name(x,y)
#define mangle_name_line(x) mangle_name2(x, __LINE__)
#define defer( code ) struct mangle_name_line(x) { mangle_name_line(x)::~mangle_name_line(x)() { [&](){ code };  } } mangle_name_line(x) mangle_name_line(__defer__);

#define _NX_ noexcept(true)


// What code in common/ needs from the side it is compiled into. Implemented in
// kernel/lib/kPlatform.cpp and user/libcommon/platform.cpp.
namespace platform {
    void* alloc_zeroed(size_t size);    // nullptr if there is no memory
    void  free(void* p);                // nullptr is fine
    [[noreturn]] void fatal(const char* message);

    bool EnsurePath(const kstd::string& path);
    struct FileStringWriter {
        FileStringWriter(const kstd::string& filename) _NX_;
        bool open() _NX_;
        void append_line(const kstd::string& line) _NX_;
        void append(const kstd::string& text) _NX_;
        ~FileStringWriter() _NX_;

        private:
        FILE* m_file = NULL;
        kstd::string m_filename;
    };

    struct Buffer {
        Buffer() _NX_;
        Buffer(uint32_t size) _NX_;
        Buffer(const Buffer& b) _NX_;
        Buffer(Buffer&& b) _NX_;
        ~Buffer() _NX_;

        bool increase(uint32_t size) _NX_;
        bool append(void* data, uint32_t size) _NX_;
        void* raw() const _NX_;
        uint32_t size() const _NX_;
        
        private:
        uint32_t m_buffer_size = 0;
        void* m_buffer = NULL;
    };

    
    struct File {
        File(const kstd::string& path) _NX_;
        bool exists() const _NX_;
        bool write(const Buffer& b) const _NX_;
        bool read(Buffer& b) const _NX_;
        inline static bool copy(const kstd::string& source, const kstd::string& dest) _NX_ {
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
