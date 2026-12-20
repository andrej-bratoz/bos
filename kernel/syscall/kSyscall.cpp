#include "syscall/kSyscall.h"
#include <bos/error.h>
#include <bos/event.h>
#include <bos/file.h>
#include <bos/framebuffer.h>
#include <bos/syscall.h>
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kIdt.h"
#include "arch/x86_64/kUser.h"
#include "console/kConsole.h"
#include "console/kLineInput.h"
#include "drivers/input/kInput.h"
#include "drivers/serial/kSerial.h"
#include "drivers/timer/kRtc.h"
#include "drivers/timer/kTimer.h"
#include "drivers/video/kFramebuffer.h"
#include "fs/kFat.h"
#include "base/cstring.h"
#include "mm/kHeap.h"
#include "mm/kMemory.h"
#include "mm/kVmm.h"
#include "proc/kProcess.h"

extern kernel::Framebuffer* g_Framebuffer;

namespace {
    using namespace kernel;

    // ---- user memory -----------------------------------------------------------
    // Check a user pointer right before each use. A check from before a block()
    // is worthless: another thread may have exited, and its stack with it.

    bool copy_to_user(uint64_t to, const void* from, size_t size) {
        if (!mm::vmm_user_accessible(to, size, true))
            return false;
        memcpy((void*)to, from, size);
        return true;
    }

    // Returns the length, or -BOS_E... (EINVAL if it doesn't fit).
    int copy_string_from_user(uint64_t from, char* to, size_t capacity) {
        for (size_t i = 0; i < capacity; i++) {
            if ((i == 0 || (from + i) % mm::kPageSize == 0) && !mm::vmm_user_accessible(from + i, 1, false))
                return -BOS_EFAULT;
            to[i] = *(const char*)(from + i);
            if (!to[i])
                return (int)i;
        }
        return -BOS_EINVAL;
    }

    // timeout_ms as programs give it: negative = forever.
    uint64_t deadline_after(int64_t timeout_ms) {
        return timeout_ms < 0 ? sched::kNever : timer::uptime_ms() + timeout_ms;
    }

    // ---- files and console -----------------------------------------------------

    constexpr int kFirstFileFd = 3;

    using OpenFile = proc::Process::OpenFile;

    OpenFile* file_from_fd(int fd) {
        proc::Process* p = proc::current();
        int i = fd - kFirstFileFd;
        return i >= 0 && i < proc::kMaxFiles && p->files[i].open ? &p->files[i] : nullptr;
    }

    int64_t read_console(uint64_t buffer, uint64_t size) {
        proc::Process& p = *proc::current();
        static bool busy;               // one reader at a time, or lines would mix
        {
            arch::InterruptsOff guard;
            while (busy && !sched::killed())
                sched::block(&busy, sched::kNever);
        }
        if (sched::killed())
            return -BOS_EINTR;
        if (p.line_position == p.line_length) {
            if (proc::display_is_taken())
                return -BOS_EBUSY;      // the keys belong to that program
            char line[proc::Process::kMaxLine];
            busy = true;
            int length = console::read_line(line, sizeof(line) - 1);
            busy = false;
            sched::wake(&busy);
            if (length < 0)
                return -BOS_EINTR;
            memcpy(p.line, line, length);
            p.line[length] = '\n';
            p.line_length = length + 1;
            p.line_position = 0;
        }
        size_t n = p.line_length - p.line_position;
        if (n > size)
            n = size;
        if (!copy_to_user(buffer, p.line + p.line_position, n))
            return -BOS_EFAULT;
        p.line_position += n;
        return n;
    }

    int64_t sys_read(int fd, uint64_t buffer, uint64_t size) {
        if (!mm::vmm_user_accessible(buffer, size, true))
            return -BOS_EFAULT;
        if (size == 0)
            return 0;
        if (fd == BOS_STDIN)
            return read_console(buffer, size);
        OpenFile* f = file_from_fd(fd);
        if (!f || (f->flags & BOS_O_WRONLY))
            return -BOS_EBADF;
        return fs::read(&f->file, (void*)buffer, size);     // never blocks
    }

    int64_t write_file(int fd, uint64_t buffer, uint64_t size) {
        OpenFile* f = file_from_fd(fd);
        if (!f || !(f->flags & (BOS_O_WRONLY | BOS_O_RDWR)))
            return -BOS_EBADF;
        if (!mm::vmm_user_accessible(buffer, size, false))
            return -BOS_EFAULT;
        if (f->flags & BOS_O_APPEND)
            if (int error = fs::seek_end(&f->file))
                return error;
        return fs::write(&f->file, (const void*)buffer, size);      // never blocks
    }

    int64_t sys_write(int fd, uint64_t buffer, uint64_t size) {
        if (fd != BOS_STDOUT && fd != BOS_STDERR)
            return write_file(fd, buffer, size);
        // In chunks, so that a lot of text doesn't hold up the other threads.
        constexpr uint64_t kChunk = 256;
        uint64_t done = 0;
        do {
            uint64_t n = size - done < kChunk ? size - done : kChunk;
            if (!mm::vmm_user_accessible(buffer + done, n, false))
                return done ? (int64_t)done : -BOS_EFAULT;
            for (uint64_t i = 0; i < n; i++) {
                char c = ((const char*)buffer)[done + i];
                console::putc(c);
                debug::kSerialPutc(c);          // so output can be copied from the host
            }
            done += n;
            if (done < size)
                sched::yield_if_needed();
        } while (done < size && !sched::killed());
        return done;
    }

    int open_file(const char* path, int flags, fs::File* out) {
        constexpr int kAccess = BOS_O_WRONLY | BOS_O_RDWR;
        constexpr int kKnown  = kAccess | BOS_O_CREAT | BOS_O_EXCL | BOS_O_TRUNC | BOS_O_APPEND;
        const bool writing = flags & kAccess;
        if ((flags & ~kKnown) || (flags & kAccess) == kAccess ||
            (!writing && (flags & (BOS_O_TRUNC | BOS_O_APPEND))))
            return -BOS_EINVAL;

        int error = fs::open(path, out);
        if (error == -BOS_ENOENT && (flags & BOS_O_CREAT))
            return fs::create(path, out);
        if ((flags & BOS_O_CREAT) && (flags & BOS_O_EXCL) && (!error || error == -BOS_EISDIR))
            return -BOS_EEXIST;
        if (error)
            return error;
        // Either one writer or any number of readers (see fs/kFat.h).
        if (proc::file_is_open(out->info, !writing))
            return -BOS_EBUSY;
        if (writing && out->info.read_only)
            return -BOS_EACCES;
        return flags & BOS_O_TRUNC ? fs::create(path, out) : 0;
    }

    int64_t sys_open(uint64_t user_path, int flags) {
        proc::Process* p = proc::current();
        char path[proc::kMaxPath];
        int length = copy_string_from_user(user_path, path, sizeof(path));
        if (length < 0)
            return length;
        for (int i = 0; i < proc::kMaxFiles; i++) {
            OpenFile& f = p->files[i];
            if (f.open)
                continue;
            int error = open_file(path, flags, &f.file);
            if (error)
                return error;
            f.flags = flags;
            f.open = true;
            return i + kFirstFileFd;
        }
        return -BOS_EMFILE;
    }

    int64_t sys_close(int fd) {
        OpenFile* f = file_from_fd(fd);
        return f ? proc::close_file(f) : -BOS_EBADF;
    }

    int64_t sys_remove(uint64_t user_path) {
        char path[proc::kMaxPath];
        int length = copy_string_from_user(user_path, path, sizeof(path));
        if (length < 0)
            return length;
        fs::FileInfo info;
        int error = fs::find(path, &info);
        if (!error && proc::file_is_open(info, false))
            error = -BOS_EBUSY;
        if (!error)
            error = fs::remove(path);
        return error ? error : fs::flush();
    }

    int64_t sys_mkdir(uint64_t user_path) {
        char path[proc::kMaxPath];
        int length = copy_string_from_user(user_path, path, sizeof(path));
        if (length < 0)
            return length;
        int error = fs::make_directory(path);
        return error ? error : fs::flush();
    }

    void to_user_info(const fs::FileInfo& f, bos_file_info* out) {
        memset(out, 0, sizeof(*out));
        memcpy(out->name, f.name, sizeof(out->name));
        out->directory = f.directory;
        out->read_only = f.read_only;
        out->size = f.size;
        if (f.modified_date) {
            bos_date& d = out->modified;
            d.year   = (uint16_t)(1980 + (f.modified_date >> 9));
            d.month  = (uint8_t)(f.modified_date >> 5 & 15);
            d.day    = (uint8_t)(f.modified_date & 31);
            d.hour   = (uint8_t)(f.modified_time >> 11);
            d.minute = (uint8_t)(f.modified_time >> 5 & 63);
            d.second = (uint8_t)((f.modified_time & 31) * 2);
        }
    }

    int64_t sys_file_info(uint64_t user_path, uint64_t out) {
        char path[proc::kMaxPath];
        int length = copy_string_from_user(user_path, path, sizeof(path));
        if (length < 0)
            return length;
        fs::FileInfo info;
        int error = fs::find(path, &info);
        if (error)
            return error;
        bos_file_info result;
        to_user_info(info, &result);
        if (!result.name[0])
            memcpy(result.name, "/", 2);            // the root has no entry, so no name
        return copy_to_user(out, &result, sizeof(result)) ? 0 : -BOS_EFAULT;
    }

    // Stateless: the program keeps the index. Entries added or removed between
    // two calls can make it miss or repeat one, as with readdir on Unix.
    int64_t sys_read_dir(uint64_t user_path, uint64_t index, uint64_t out) {
        char path[proc::kMaxPath];
        int length = copy_string_from_user(user_path, path, sizeof(path));
        if (length < 0)
            return length;
        if (index > UINT32_MAX)
            return 0;
        fs::FileInfo directory, entry;
        int result = fs::find(path, &directory);
        if (!result)
            result = fs::entry_at(directory, (uint32_t)index, &entry);
        if (result != 1)
            return result;
        bos_file_info info;
        to_user_info(entry, &info);
        return copy_to_user(out, &info, sizeof(info)) ? 1 : -BOS_EFAULT;
    }

    // ---- memory and time -------------------------------------------------------

    int64_t sys_sbrk(uint64_t grow) {
        proc::Process& p = *proc::current();
        if (grow > proc::kUserHeapEnd - p.heap_end)
            return -BOS_ENOMEM;
        uint64_t old_end = p.heap_end;
        uint64_t mapped = mm::align_up(old_end + grow, mm::kPageSize);
        if (mapped > p.heap_mapped) {
            int error = proc::user_alloc(p.heap_mapped, mapped - p.heap_mapped, mm::kMapWrite);
            if (error)
                return error;
            p.heap_mapped = mapped;
        }
        p.heap_end = old_end + grow;
        return old_end;
    }

    int64_t sys_get_date(uint64_t out) {
        bos_date date;
        if (!rtc::read(&date))
            return -BOS_EIO;
        return copy_to_user(out, &date, sizeof(date)) ? 0 : -BOS_EFAULT;
    }

    int64_t sys_sleep_ms(uint64_t ms) {
        if (ms == 0)
            return 0;
        // One extra tick, because the current one is already partly over.
        uint64_t end;
        if (__builtin_add_overflow(timer::uptime_ms() + 1000 / timer::kHz, ms, &end))
            end = sched::kNever;
        arch::InterruptsOff guard;
        while (timer::uptime_ms() < end && !sched::killed())
            sched::block(nullptr, end);
        return 0;
    }

    // ---- display and input -----------------------------------------------------

    int64_t sys_map_framebuffer(uint64_t out) {
        if (!mm::vmm_user_accessible(out, sizeof(bos_framebuffer), true))
            return -BOS_EFAULT;
        int error = proc::map_framebuffer();
        if (error)
            return error;
        const Framebuffer& fb = *g_Framebuffer;
        bos_framebuffer info = {};
        info.pixels = (uint32_t*)(proc::kUserFramebuffer + mm::virt_to_phys(fb.buffer()) % mm::kPageSize);
        info.width  = fb.width();
        info.height = fb.height();
        info.pitch  = fb.stride();
        info.red_shift   = fb.format().red_shift;
        info.green_shift = fb.format().green_shift;
        info.blue_shift  = fb.format().blue_shift;
        return copy_to_user(out, &info, sizeof(info)) ? 0 : -BOS_EFAULT;
    }

    int64_t sys_get_event(uint64_t out, int timeout_ms) {
        if (!mm::vmm_user_accessible(out, sizeof(bos_event), true))
            return -BOS_EFAULT;
        int error = proc::claim_display();
        if (error)
            return error;
        uint64_t deadline = deadline_after(timeout_ms);
        bos_event event;
        while (!input::poll(&event)) {
            if (sched::killed())
                return -BOS_EINTR;
            if (timer::uptime_ms() >= deadline)
                return 0;
            input::wait(deadline);
        }
        return copy_to_user(out, &event, sizeof(event)) ? 1 : -BOS_EFAULT;
    }

    // ---- processes and threads -------------------------------------------------

    int64_t sys_spawn(uint64_t user_path, uint64_t user_argv) {
        char path[proc::kMaxPath];
        int error = copy_string_from_user(user_path, path, sizeof(path));
        if (error < 0)
            return error;

        const char* argv[proc::kMaxArgs] = { path };
        int argc = 1;
        char* strings = nullptr;
        if (user_argv) {
            strings = (char*)mm::kmalloc(proc::kMaxArgBytes);
            if (!strings)
                return -BOS_ENOMEM;
            size_t used = 0;
            error = 0;
            for (argc = 0; ; argc++) {
                uint64_t slot = user_argv + argc * 8;
                if (!mm::vmm_user_accessible(slot, 8, false)) {
                    error = -BOS_EFAULT;
                    break;
                }
                uint64_t string = *(const uint64_t*)slot;
                if (!string)
                    break;
                if (argc == proc::kMaxArgs) {
                    error = -BOS_EINVAL;
                    break;
                }
                int length = copy_string_from_user(string, strings + used, proc::kMaxArgBytes - used);
                if (length < 0) {
                    error = length;
                    break;
                }
                argv[argc] = strings + used;
                used += length + 1;
            }
        }
        int pid = error < 0 ? error : proc::spawn(path, argc, argv, proc::current());
        mm::kfree(strings);
        return pid;
    }

    int64_t sys_wait(int pid, uint64_t user_code, int timeout_ms) {
        // Check first: once wait() has returned, the exit code can't be asked for again.
        if (user_code && !mm::vmm_user_accessible(user_code, sizeof(int), true))
            return -BOS_EFAULT;
        int code = 0;
        int result = proc::wait(pid, &code, deadline_after(timeout_ms));
        if (result > 0 && user_code && !copy_to_user(user_code, &code, sizeof(code)))
            return -BOS_EFAULT;
        return result;
    }

    int64_t sys_thread_join(int id, uint64_t user_result) {
        if (user_result && !mm::vmm_user_accessible(user_result, sizeof(int), true))
            return -BOS_EFAULT;
        int value = 0;
        int error = proc::join_thread(id, &value);
        if (!error && user_result && !copy_to_user(user_result, &value, sizeof(value)))
            return -BOS_EFAULT;
        return error;
    }

    int64_t sys_set_tls(uint64_t base) {
        if (base >= arch::kUserEnd)
            return -BOS_EINVAL;         // the CPU would fault in the kernel
        sched::current()->fs_base = base;
        arch::set_user_fs(base);
        return 0;
    }

    // Threads meet at the physical address of the word, so this will also work
    // between processes that share memory.
    const void* futex_channel(uint64_t address) {
        uint64_t phys;
        if (address % 4 != 0 || !mm::vmm_user_accessible(address, 4, false) ||
            !mm::vmm_translate(address, &phys))
            return nullptr;
        return mm::phys_to_virt(phys);
    }

    int64_t sys_futex_wait(uint64_t address, uint32_t expected, int timeout_ms) {
        const void* channel = futex_channel(address);
        if (!channel)
            return -BOS_EFAULT;
        arch::InterruptsOff guard;
        if (*(volatile const uint32_t*)address != expected)
            return -BOS_EAGAIN;
        if (sched::block(channel, deadline_after(timeout_ms)))
            return 0;
        return sched::killed() ? -BOS_EINTR : -BOS_ETIMEDOUT;
    }

    int64_t sys_futex_wake(uint64_t address, int count) {
        const void* channel = futex_channel(address);
        return channel ? sched::wake(channel, count) : -BOS_EFAULT;
    }

    int64_t dispatch(uint64_t number, uint64_t a, uint64_t b, uint64_t c) {
        switch (number) {
        case BOS_SYS_EXIT:            proc::exit((int)a);
        case BOS_SYS_READ:            return sys_read((int)a, b, c);
        case BOS_SYS_WRITE:           return sys_write((int)a, b, c);
        case BOS_SYS_OPEN:            return sys_open(a, (int)b);
        case BOS_SYS_CLOSE:           return sys_close((int)a);
        case BOS_SYS_SBRK:            return sys_sbrk(a);
        case BOS_SYS_SLEEP_MS:        return sys_sleep_ms(a);
        case BOS_SYS_UPTIME_MS:       return timer::uptime_ms();
        case BOS_SYS_MAP_FRAMEBUFFER: return sys_map_framebuffer(a);
        case BOS_SYS_GET_EVENT:       return sys_get_event(a, (int)b);
        case BOS_SYS_SPAWN:           return sys_spawn(a, b);
        case BOS_SYS_WAIT:            return sys_wait((int)a, b, (int)c);
        case BOS_SYS_KILL:            return proc::kill((int)a);
        case BOS_SYS_GET_PID:         return proc::current()->pid;
        case BOS_SYS_THREAD_CREATE:   return proc::create_thread(a, b, c);
        case BOS_SYS_THREAD_EXIT:     proc::exit_thread((int)a);
        case BOS_SYS_THREAD_JOIN:     return sys_thread_join((int)a, b);
        case BOS_SYS_YIELD:           sched::yield(); return 0;
        case BOS_SYS_SET_TLS:         return sys_set_tls(a);
        case BOS_SYS_FUTEX_WAIT:      return sys_futex_wait(a, (uint32_t)b, (int)c);
        case BOS_SYS_FUTEX_WAKE:      return sys_futex_wake(a, (int)b);
        case BOS_SYS_REMOVE:          return sys_remove(a);
        case BOS_SYS_MKDIR:           return sys_mkdir(a);
        case BOS_SYS_GET_DATE:        return sys_get_date(a);
        case BOS_SYS_FILE_INFO:       return sys_file_info(a, b);
        case BOS_SYS_READ_DIR:        return sys_read_dir(a, b, c);
        default:                      return -BOS_ENOSYS;
        }
    }

    void on_syscall(arch::InterruptFrame* f) {
        // The gate turned interrupts off, but devices shouldn't have to wait for us.
        __asm__ volatile ("sti");
        f->rax = dispatch(f->rax, f->rdi, f->rsi, f->rdx);
    }
}

namespace kernel::syscall {
    void init() {
        arch::idt_set_handler(BOS_SYSCALL_VECTOR, on_syscall);
        arch::idt_set_user_callable(BOS_SYSCALL_VECTOR, true);
    }
}
