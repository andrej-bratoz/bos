#pragma once
#include "core/kObject.h"
#include "fs/kVfs.h"

// An open file, as a handle gives it to a program.
namespace kernel::fs {
    class FileObject final : public Object {
    public:
        // Opens `path` with BOS_O_... flags (bos/syscall.h). A file has either
        // one writer or any number of readers: -BOS_EBUSY otherwise.
        static int open(const char* path, int flags, FileObject** out);

        // Does any handle have this file open (for writing)?
        static bool is_open(const FileInfo& file, bool for_writing);

        const char* type() const override { return "file"; }
        int64_t read(uint64_t buffer, uint64_t size) override;
        int64_t write(uint64_t buffer, uint64_t size) override;

    private:
        FileObject(const File& file, int flags);
        ~FileObject() override;
        int close() override;           // waits until a written file is on the disk

        bool writing() const;

        File        m_file;
        int         m_flags;
        FileObject* m_next;             // all open files, for is_open()
    };
}
