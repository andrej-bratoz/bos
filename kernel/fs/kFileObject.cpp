#include "fs/kFileObject.h"
#include <bos/syscall.h>
#include "mm/kUserMemory.h"

namespace {
    kernel::fs::FileObject* g_open_files;

    // Data goes through a buffer of the kernel's: a driver must never fault
    // halfway through, with the filesystem locked, on a bad program address.
    constexpr size_t kChunk = 4096;
}

namespace kernel::fs {
    int FileObject::open(const char* path, int flags, FileObject** out) {
        constexpr int kAccess = BOS_O_WRONLY | BOS_O_RDWR;
        constexpr int kKnown  = kAccess | BOS_O_CREAT | BOS_O_EXCL | BOS_O_TRUNC | BOS_O_APPEND;
        const bool writing = flags & kAccess;
        if ((flags & ~kKnown) || (flags & kAccess) == kAccess ||
            (!writing && (flags & (BOS_O_TRUNC | BOS_O_APPEND))))
            return -BOS_EINVAL;

        File file;
        int error = fs::open(path, &file);
        if (error == -BOS_ENOENT && (flags & BOS_O_CREAT)) {
            error = fs::create(path, &file);
        } else if ((flags & BOS_O_CREAT) && (flags & BOS_O_EXCL) && (!error || error == -BOS_EISDIR)) {
            return -BOS_EEXIST;
        } else if (!error) {
            if (is_open(file.info, !writing))
                return -BOS_EBUSY;
            if (writing && file.info.read_only)
                return -BOS_EACCES;
            if (flags & BOS_O_TRUNC)
                error = fs::create(path, &file);
        }
        if (error)
            return error;
        *out = new FileObject(file, flags);
        return 0;
    }

    bool FileObject::is_open(const FileInfo& file, bool for_writing) {
        for (FileObject* f = g_open_files; f; f = f->m_next)
            if (same_file(f->m_file.info, file) && (!for_writing || f->writing()))
                return true;
        return false;
    }

    FileObject::FileObject(const File& file, int flags) : m_file(file), m_flags(flags), m_next(g_open_files) {
        g_open_files = this;
    }

    FileObject::~FileObject() {
        FileObject** link = &g_open_files;
        while (*link != this)
            link = &(*link)->m_next;
        *link = m_next;
    }

    bool FileObject::writing() const { return m_flags & (BOS_O_WRONLY | BOS_O_RDWR); }

    // Both return what was done before an error, if anything; a bad address
    // can leave the position past data the program didn't get.
    int64_t FileObject::read(uint64_t buffer, uint64_t size) {
        if (m_flags & BOS_O_WRONLY)
            return -BOS_EBADF;
        uint8_t* chunk = new uint8_t[kChunk];
        int64_t done = 0, result = 0;
        while ((uint64_t)done < size) {
            uint64_t want = size - done < kChunk ? size - done : kChunk;
            result = fs::read(&m_file, chunk, want);
            if (result <= 0)
                break;
            if (!mm::copy_to_user(buffer + done, chunk, result)) {
                result = -BOS_EFAULT;
                break;
            }
            done += result;
            if ((uint64_t)result < want)
                break;                      // the end of the file
        }
        delete[] chunk;
        return done ? done : result;
    }

    int64_t FileObject::write(uint64_t buffer, uint64_t size) {
        if (!writing())
            return -BOS_EBADF;
        if (m_flags & BOS_O_APPEND)
            if (int error = fs::seek_end(&m_file))
                return error;
        uint8_t* chunk = new uint8_t[kChunk];
        int64_t done = 0, result = 0;
        while ((uint64_t)done < size) {
            uint64_t want = size - done < kChunk ? size - done : kChunk;
            if (!mm::copy_from_user(chunk, buffer + done, want)) {
                result = -BOS_EFAULT;
                break;
            }
            result = fs::write(&m_file, chunk, want);
            if (result <= 0)
                break;
            done += result;
            if ((uint64_t)result < want)
                break;                      // the disk is full
        }
        delete[] chunk;
        return done ? done : result;
    }

    int FileObject::close() { return writing() ? fs::flush() : 0; }
}
