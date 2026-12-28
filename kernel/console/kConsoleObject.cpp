#include "console/kConsoleObject.h"
#include "arch/x86_64/kCpu.h"
#include "console/kConsole.h"
#include "console/kLineInput.h"
#include "drivers/serial/kSerial.h"
#include "base/cstring.h"
#include "mm/kUserMemory.h"
#include "proc/kProcess.h"
#include "proc/kSched.h"

namespace {
    using namespace kernel;

    class Console final : public Object {
    public:
        const char* type() const override { return "console"; }

        // The rest of the last typed line, with its '\n'; a new line once it's used up.
        int64_t read(uint64_t buffer, uint64_t size) override {
            {
                arch::InterruptsOff guard;
                while (m_busy && !sched::killed())     // one reader at a time, or lines would mix
                    sched::block(&m_busy, sched::kNever);
            }
            if (sched::killed())
                return -BOS_EINTR;
            if (m_position == m_length) {
                if (proc::display_is_taken())
                    return -BOS_EBUSY;      // the keys belong to that program
                char line[kMaxLine];
                m_busy = true;
                int length = console::read_line(line, sizeof(line) - 1);
                m_busy = false;
                sched::wake(&m_busy);
                if (length < 0)
                    return -BOS_EINTR;
                memcpy(m_line, line, length);
                m_line[length] = '\n';
                m_length = length + 1;
                m_position = 0;
            }
            size_t n = m_length - m_position;
            if (n > size)
                n = size;
            if (!mm::copy_to_user(buffer, m_line + m_position, n))
                return -BOS_EFAULT;
            m_position += n;
            return n;
        }

        int64_t write(uint64_t buffer, uint64_t size) override {
            // In chunks, so that a lot of text doesn't hold up the other threads.
            constexpr uint64_t kChunk = 256;
            uint64_t done = 0;
            do {
                uint64_t n = size - done < kChunk ? size - done : kChunk;
                char text[kChunk];
                if (!mm::copy_from_user(text, buffer + done, n))
                    return done ? (int64_t)done : -BOS_EFAULT;
                for (uint64_t i = 0; i < n; i++) {
                    char c = text[i];
                    console::putc(c);
                    debug::kSerialPutc(c);          // so output can be copied from the host
                }
                done += n;
                if (done < size)
                    sched::yield_if_needed();
            } while (done < size && !sched::killed());
            return done;
        }

    protected:
        int close() override { return 0; }      // never: object() keeps a handle

    private:
        static constexpr size_t kMaxLine = 256;
        char   m_line[kMaxLine];
        size_t m_length = 0, m_position = 0;
        bool   m_busy = false;
    };
}

namespace kernel::console {
    Object* object() {
        static Console* console = new Console;  // its first handle is never released
        return console;
    }
}
