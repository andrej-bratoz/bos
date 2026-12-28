#pragma once
#include <stddef.h>
#include <stdint.h>
#include <bos/error.h>

// Anything a program reaches through a handle (what C calls a file descriptor):
// an open file, the console, and later pipes, windows or shared memory.
//
// Handles are counted: the object lives until the last handle to it is
// closed, by the program or when it exits. A process started with spawn()
// shares handles 0, 1 and 2 of the one that started it.
namespace kernel {
    class Object {
    public:
        virtual const char* type() const = 0;      // "file", "console": for messages

        // `buffer` is an address in the current program. Check it right before
        // touching it, e.g. with mm::copy_to_user (see mm/kUserMemory.h), and again
        // after blocking. The number of bytes, or -BOS_E...; 0 = the end (read).
        // -BOS_EBADF if this object can't be read, or written.
        virtual int64_t read(uint64_t, uint64_t) { return -BOS_EBADF; }
        virtual int64_t write(uint64_t, uint64_t) { return -BOS_EBADF; }

        // One more handle to it.
        void retain() { m_handles++; }

        // One handle fewer. After the last one, close() runs and the object is
        // deleted. Returns what close() returned, or 0.
        int release() {
            if (--m_handles > 0)
                return 0;
            int result = close();
            delete this;
            return result;
        }

    protected:
        virtual ~Object() = default;
        // The last handle is gone: finish up, e.g. write what is still buffered.
        virtual int close() { return 0; }

    private:
        int m_handles = 1;      // whoever creates it has the first
    };
}
