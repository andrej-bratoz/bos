#include "proc/kProcess.h"
#include <bos/error.h>
#include <bos/syscall.h>
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kUser.h"
#include "console/kConsole.h"
#include "console/kLineInput.h"
#include "drivers/input/kKeyboard.h"
#include "drivers/serial/kSerial.h"
#include "drivers/timer/kTimer.h"
#include "fs/kFat.h"
#include "lib/kString.h"
#include "mm/kHeap.h"
#include "mm/kMemory.h"
#include "mm/kPmm.h"
#include "mm/kVmm.h"
#include "proc/kElf.h"

namespace {
    using namespace kernel;
    using namespace kernel::proc;
    using console::print;

    constexpr int    kFirstFileFd = 3;
    constexpr int    kMaxFiles    = 16;
    constexpr size_t kMaxPath     = 256;
    constexpr size_t kMaxLine     = 256;
    // Kept free for the kernel, so a greedy program can't starve it.
    constexpr size_t kReservedPages = 1024;

    struct Process {
        const char* name;
        uint64_t heap_end;          // what sbrk reports, any alignment
        uint64_t heap_mapped;       // end of the mapped heap pages
        bool     file_open[kMaxFiles];
        fs::File files[kMaxFiles];
        char     line[kMaxLine];    // last line typed, handed out by read(0)
        size_t   line_length, line_position;
    };
    Process g_current;

    fs::File* file_from_fd(int fd) {
        int i = fd - kFirstFileFd;
        return i >= 0 && i < kMaxFiles && g_current.file_open[i] ? &g_current.files[i] : nullptr;
    }

    // Copies a string out of user memory, checking each page before touching it.
    int copy_user_string(uint64_t from, char* to, size_t capacity) {
        for (size_t i = 0; i < capacity; i++) {
            if ((i == 0 || (from + i) % mm::kPageSize == 0) && !mm::vmm_user_accessible(from + i, 1, false))
                return -BOS_EFAULT;
            to[i] = *(const char*)(from + i);
            if (!to[i])
                return 0;
        }
        return -BOS_EINVAL;
    }

    int load_file(const char* path, LoadedImage* image) {
        fs::File file;
        int error = fs::open(path, &file);
        if (error)
            return error;
        if (file.info.size == 0)
            return -BOS_ENOEXEC;
        uint8_t* data = (uint8_t*)mm::kmalloc(file.info.size);
        if (!data)
            return -BOS_ENOMEM;
        int64_t n = fs::read(&file, data, file.info.size);
        error = n < 0 ? (int)n : elf_load(data, file.info.size, image);
        mm::kfree(data);
        return error;
    }

    // Puts the strings and the argv array at the top of the stack.
    int push_args(int argc, const char* const* argv, uint64_t* stack_pointer) {
        uint64_t sp = *stack_pointer;
        uint64_t pointers[kMaxArgs + 1] = {};
        if (argc > kMaxArgs)
            return -BOS_EINVAL;
        for (int i = 0; i < argc; i++) {
            size_t length = strlen(argv[i]) + 1;
            if (length > 1024)
                return -BOS_EINVAL;
            sp -= length;
            memcpy((void*)sp, argv[i], length);
            pointers[i] = sp;
        }
        sp = mm::align_down(sp, 16) - mm::align_up((argc + 1) * 8, 16);
        memcpy((void*)sp, pointers, (argc + 1) * 8);
        *stack_pointer = sp;
        return 0;
    }
}

namespace kernel::proc {
    int user_alloc(uint64_t virt, uint64_t size, uint32_t map_flags) {
        uint64_t pages = size / mm::kPageSize;
        uint64_t tables = pages / 512 + 4;
        if (pages + tables + kReservedPages > mm::pmm_free_page_count())
            return -BOS_ENOMEM;
        for (uint64_t i = 0; i < pages; i++) {
            uint64_t page = virt + i * mm::kPageSize, phys;
            if (mm::vmm_translate(page, &phys))
                return -BOS_ENOEXEC;            // two segments share a page
            phys = mm::pmm_alloc_page();
            if (!phys)
                return -BOS_ENOMEM;
            memset(mm::phys_to_virt(phys), 0, mm::kPageSize);
            mm::vmm_map(page, phys, mm::kPageSize, map_flags | mm::kMapUser);
        }
        return 0;
    }

    bool run(const char* path, int argc, const char* const* argv, int* result) {
        g_current = {};
        g_current.name = path;

        LoadedImage image;
        uint64_t sp = kUserStackTop;
        int error = load_file(path, &image);
        if (!error)
            error = user_alloc(kUserStackTop - kUserStackSize, kUserStackSize, mm::kMapWrite);
        if (!error)
            error = push_args(argc, argv, &sp);

        if (error) {
            *result = error;
        } else {
            g_current.heap_end = g_current.heap_mapped = image.end;
            input::take_interrupt();            // forget an old Ctrl+C
            *result = arch::user_run(image.entry, sp, argc, sp);
        }
        mm::vmm_destroy_user();
        return !error;
    }

    void exit(int code) { arch::user_leave(code); }

    void on_fault(const arch::InterruptFrame* f, const char* name) {
        console::fresh_line();
        print("%s crashed: %s at %lx", g_current.name, name, f->rip);
        if (f->vector == 14)
            print(", %s address %lx", (f->error_code & 16) ? "executing" :
                  (f->error_code & 2) ? "writing" : "reading", arch::read_cr2());
        print("\n");
        exit(kExitKilled);
    }

    void before_return_to_user() {
        if (input::take_interrupt()) {
            input::keyboard_flush();            // the Ctrl+C itself is still queued
            console::fresh_line();
            print("^C\n");
            exit(kExitInterrupted);
        }
    }

    int64_t sys_read(int fd, uint64_t buffer, uint64_t size) {
        if (!mm::vmm_user_accessible(buffer, size, true))
            return -BOS_EFAULT;
        if (size == 0)
            return 0;
        if (fd == BOS_STDIN) {
            Process& p = g_current;
            if (p.line_position == p.line_length) {
                int length = console::read_line(p.line, kMaxLine - 1);
                if (length < 0)
                    return -BOS_EINTR;
                p.line[length] = '\n';          // replaces the terminator
                p.line_length = length + 1;
                p.line_position = 0;
            }
            size_t n = p.line_length - p.line_position;
            if (n > size)
                n = size;
            memcpy((void*)buffer, p.line + p.line_position, n);
            p.line_position += n;
            return n;
        }
        fs::File* file = file_from_fd(fd);
        return file ? fs::read(file, (void*)buffer, size) : -BOS_EBADF;
    }

    int64_t sys_write(int fd, uint64_t buffer, uint64_t size) {
        if (fd != BOS_STDOUT && fd != BOS_STDERR)
            return -BOS_EBADF;
        if (!mm::vmm_user_accessible(buffer, size, false))
            return -BOS_EFAULT;
        for (uint64_t i = 0; i < size; i++) {
            if (input::interrupt_pending())
                return i;
            char c = ((const char*)buffer)[i];
            console::putc(c);
            debug::kSerialPutc(c);              // so output can be copied from the host
        }
        return size;
    }

    int64_t sys_open(uint64_t user_path) {
        char path[kMaxPath];
        int error = copy_user_string(user_path, path, sizeof(path));
        if (error)
            return error;
        for (int i = 0; i < kMaxFiles; i++) {
            if (g_current.file_open[i])
                continue;
            error = fs::open(path, &g_current.files[i]);
            if (error)
                return error;
            g_current.file_open[i] = true;
            return i + kFirstFileFd;
        }
        return -BOS_EMFILE;
    }

    int64_t sys_close(int fd) {
        if (!file_from_fd(fd))
            return -BOS_EBADF;
        g_current.file_open[fd - kFirstFileFd] = false;
        return 0;
    }

    int64_t sys_sbrk(uint64_t grow) {
        Process& p = g_current;
        if (grow > kUserHeapEnd - p.heap_end)
            return -BOS_ENOMEM;
        uint64_t old_end = p.heap_end;
        uint64_t mapped = mm::align_up(old_end + grow, mm::kPageSize);
        if (mapped > p.heap_mapped) {
            int error = user_alloc(p.heap_mapped, mapped - p.heap_mapped, mm::kMapWrite);
            if (error)
                return error;
            p.heap_mapped = mapped;
        }
        p.heap_end = old_end + grow;
        return old_end;
    }

    int64_t sys_sleep_ms(uint64_t ms) {
        uint64_t start = timer::uptime_ms();
        if (ms == 0)
            return 0;
        for (;;) {
            // One extra tick, because the current one is already partly over.
            uint64_t elapsed = timer::uptime_ms() - start;
            if (elapsed >= ms && elapsed - ms >= 1000 / timer::kHz)
                return 0;
            if (input::interrupt_pending())
                return -BOS_EINTR;
            __asm__ volatile ("hlt");
        }
    }
}
