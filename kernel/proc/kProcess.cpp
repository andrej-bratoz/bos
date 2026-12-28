#include "proc/kProcess.h"
#include <bos/error.h>
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kUser.h"
#include "console/kConsole.h"
#include "console/kConsoleObject.h"
#include "core/kPanic.h"
#include "drivers/input/kInput.h"
#include "drivers/serial/kSerial.h"
#include "drivers/video/kFramebuffer.h"
#include "fs/kVfs.h"
#include <bos/syscall.h>
#include "lib/kStdIO.h"
#include "base/cstring.h"
#include "mm/kHeap.h"
#include "mm/kMemory.h"
#include "mm/kPmm.h"
#include "mm/kVmm.h"
#include "proc/kElf.h"

extern kernel::Framebuffer* g_Framebuffer;

namespace {
    using namespace kernel;
    using namespace kernel::proc;

    // Kept free for the kernel, so a greedy program can't starve it.
    constexpr size_t kReservedPages = 1024;

    Process  g_kernel;              // pid 0: the prompt and the idle thread
    Process* g_processes = &g_kernel;
    int      g_next_pid = 1;
    Process* g_display_owner;

    bool enough_memory(uint64_t pages) { return pages + kReservedPages <= mm::pmm_free_page_count(); }

    Process* find_process(int pid) {
        for (Process* p = g_processes; p; p = p->next)
            if (p->pid == pid)
                return p;
        return nullptr;
    }

    int process_count() {
        int n = 0;
        for (Process* p = g_processes; p; p = p->next)
            n++;
        return n;
    }

    // The prompt waits for its programs and for Ctrl+C at the same time.
    const void* wait_channel(const Process* parent) {
        return parent == &g_kernel ? input::interrupt_channel() : parent;
    }

    void put_everywhere(char c) {
        console::putc(c);
        debug::kSerialPutc(c);
    }

    __attribute__((format(printf, 1, 2)))
    void report(const char* fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        vformat(put_everywhere, fmt, ap);
        va_end(ap);
    }

    uint64_t stack_top(int slot) { return kUserStackTop - slot * kUserStackSpacing; }

    int alloc_stack(int slot) {
        return user_alloc(stack_top(slot) - kUserStackSize, kUserStackSize, mm::kMapWrite);
    }

    void free_stack(int slot) {
        for (uint64_t page = stack_top(slot) - kUserStackSize; page < stack_top(slot); page += mm::kPageSize) {
            uint64_t phys;
            if (mm::vmm_translate(page, &phys)) {
                mm::vmm_unmap(page, mm::kPageSize);
                mm::pmm_free_page(phys);
            }
        }
    }

    // The whole file, in kernel memory. The caller frees *data. This may sleep
    // (on the disk, or on the VFS lock), so never call it inside another process's
    // address space: the scheduler would switch back to the thread's own.
    int read_file(const char* path, uint8_t** data, size_t* size) {
        fs::File file;
        int error = fs::open(path, &file);
        if (error)
            return error;
        if (file.info.size == 0)
            return -BOS_ENOEXEC;
        if (!enough_memory(file.info.size / mm::kPageSize))
            return -BOS_ENOMEM;
        *data = (uint8_t*)mm::kmalloc(file.info.size);
        if (!*data)
            return -BOS_ENOMEM;
        int64_t n = fs::read(&file, *data, file.info.size);
        if (n != (int64_t)file.info.size) {
            mm::kfree(*data);
            *data = nullptr;
            return n < 0 ? (int)n : -BOS_EIO;
        }
        *size = file.info.size;
        return 0;
    }

    // Puts the strings and the argv array at the top of the stack.
    int push_args(int argc, const char* const* argv, uint64_t* stack_pointer) {
        uint64_t sp = *stack_pointer;
        uint64_t pointers[kMaxArgs + 1] = {};
        if (argc > kMaxArgs)
            return -BOS_EINVAL;
        size_t total = 0;
        for (int i = 0; i < argc; i++) {
            size_t length = strlen(argv[i]) + 1;
            total += length;
            if (total > kMaxArgBytes)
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

    void set_name(Process* p, const char* path) {
        const char* name = path;
        for (const char* c = path; *c; c++)
            if (*c == '/' || *c == '\\')
                name = c + 1;
        size_t n = strlen(name);
        if (n > sizeof(p->name) - 1)
            n = sizeof(p->name) - 1;
        memcpy(p->name, name, n);
        p->name[n] = '\0';
    }

    // The framebuffer in whole pages, as page tables need it.
    uint64_t framebuffer_first_page() {
        return mm::align_down(mm::virt_to_phys(g_Framebuffer->buffer()), mm::kPageSize);
    }
    uint64_t framebuffer_mapped_size() {
        uint64_t end = mm::virt_to_phys(g_Framebuffer->buffer()) + g_Framebuffer->size_bytes();
        return mm::align_up(end, mm::kPageSize) - framebuffer_first_page();
    }

    void kill_process(Process* p, int code) {
        if (p->killed)
            return;
        p->exit_code = code;
        p->killed = true;
        sched::wake_process(p);     // whatever they wait for, they notice and exit
    }

    void kill_group(int group, int code) {
        for (Process* p = g_processes; p; p = p->next)
            if (p->group == group)
                kill_process(p, code);
    }

    // Runs in the last thread of the current process, just before it exits.
    void finish_process() {
        Process* p = current();
        if (g_display_owner == p) {
            g_display_owner = nullptr;
            input::flush();                 // keys meant for the program, not for the prompt
            console::set_visible(true);
        }
        for (Object*& handle : p->handles)
            if (handle) {
                handle->release();
                handle = nullptr;
            }
        for (Process* child = g_processes; child; child = child->next)
            if (child->parent == p)
                child->parent = &g_kernel;

        uint64_t space = p->space;
        p->space = mm::vmm_kernel_space();
        mm::vmm_switch(p->space);
        mm::vmm_destroy_space(space);

        p->finished = true;
        sched::wake(wait_channel(p->parent));
        sched::wake(wait_channel(&g_kernel));   // children may have moved there
    }

    // Forget a finished process. All its threads have exited.
    void remove_process(Process* p) {
        while (sched::Thread* t = sched::find([&](sched::Thread& t) { return t.process == p; }))
            sched::destroy_thread(t);
        Process** link = &g_processes;
        while (*link != p)
            link = &(*link)->next;
        *link = p->next;
        delete p;
    }
}

namespace kernel::proc {
    void init() {
        memcpy(g_kernel.name, "kernel", 7);
        g_kernel.space = mm::vmm_kernel_space();
        sched::init(&g_kernel);
    }

    Process* current() { return sched::current()->process; }

    // ---- handles ---------------------------------------------------------------

    bool has_free_handle() {
        for (Object* h : current()->handles)
            if (!h)
                return true;
        return false;
    }

    int add_handle(Object* object) {
        Process* p = current();
        for (int fd = 0; fd < kMaxHandles; fd++)
            if (!p->handles[fd]) {
                p->handles[fd] = object;
                return fd;
            }
        object->release();
        return -BOS_EMFILE;
    }

    Object* handle(int fd) {
        return fd >= 0 && fd < kMaxHandles ? current()->handles[fd] : nullptr;
    }

    int close_handle(int fd) {
        Object* object = handle(fd);
        if (!object)
            return -BOS_EBADF;
        current()->handles[fd] = nullptr;
        return object->release();
    }

    int user_alloc(uint64_t virt, uint64_t size, uint32_t map_flags) {
        uint64_t pages = size / mm::kPageSize;
        if (!enough_memory(pages + pages / 512 + 4))    // + page tables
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

    int spawn(const char* path, int argc, const char* const* argv, Process* parent) {
        if (process_count() >= kMaxProcesses)
            return -BOS_EAGAIN;
        if (!enough_memory(16))
            return -BOS_ENOMEM;

        Process* p = new Process{};
        set_name(p, path);
        p->parent = parent;
        p->pid = g_next_pid++;
        p->group = parent == &g_kernel ? p->pid : parent->group;
        p->space = mm::vmm_create_space();
        // stdin, stdout and stderr: the parent's, or the console at the prompt.
        for (int fd = 0; fd < 3; fd++) {
            Object* h = parent->handles[fd] ? parent->handles[fd] : console::object();
            h->retain();
            p->handles[fd] = h;
        }

        // Read the file first: that may sleep. Then fill the new address space from
        // the inside, which doesn't.
        uint8_t* data = nullptr;
        size_t size = 0;
        int error = read_file(path, &data, &size);
        LoadedImage image;
        uint64_t sp = stack_top(0);
        if (!error) {
            uint64_t old_space = mm::vmm_current_space();
            mm::vmm_switch(p->space);
            error = elf_load(data, size, &image);
            if (!error)
                error = alloc_stack(0);
            if (!error)
                error = push_args(argc, argv, &sp);
            mm::vmm_switch(old_space);
        }
        mm::kfree(data);

        if (!error) {
            p->heap_end = p->heap_mapped = image.end;
            p->stack_slots = 1;
            p->live_threads = 1;
            if (!sched::create_user_thread(p, image.entry, sp, argc, sp))
                error = -BOS_ENOMEM;
        }
        if (error) {
            for (Object* h : p->handles)
                if (h)
                    h->release();
            mm::vmm_destroy_space(p->space);
            delete p;
            return error;
        }
        p->next = g_processes;
        g_processes = p;
        return p->pid;
    }

    int wait(int child_pid, int* code, uint64_t deadline) {
        arch::InterruptsOff guard;
        for (;;) {
            bool any = false;
            for (Process* p = g_processes; p; p = p->next) {
                if (p->parent != current() || (child_pid != -1 && p->pid != child_pid))
                    continue;
                any = true;
                if (p->finished) {
                    int pid = p->pid;
                    *code = p->exit_code;
                    remove_process(p);
                    return pid;
                }
            }
            if (!any)
                return -BOS_ECHILD;
            if (!sched::block(wait_channel(current()), deadline))
                return sched::killed() ? -BOS_EINTR : 0;
        }
    }

    int kill(int pid) {
        Process* p = find_process(pid);
        if (!p || p->finished || p->group != current()->group)
            return -BOS_ESRCH;
        kill_process(p, kExitKilled);
        return 0;
    }

    bool run(const char* path, int argc, const char* const* argv, int* result) {
        input::take_interrupt();                // forget an old Ctrl+C
        int leader = spawn(path, argc, argv, &g_kernel);
        if (leader < 0) {
            *result = leader;
            return false;
        }

        bool interrupted = false;
        arch::InterruptsOff guard;
        for (;;) {
            if (input::take_interrupt()) {
                interrupted = true;
                kill_group(leader, kExitInterrupted);
            }
            int code, pid;
            while ((pid = wait(-1, &code, 0)) > 0) {
                if (pid == leader) {
                    *result = code;
                    kill_group(leader, kExitKilled);    // what it left running
                }
            }
            if (pid == -BOS_ECHILD)
                break;                          // everyone is gone
            sched::block(wait_channel(&g_kernel), sched::kNever);
        }
        if (interrupted) {
            input::flush();                     // the Ctrl+C itself may still be queued
            console::fresh_line();
            console::print("^C\n");
        }
        return true;
    }

    void exit(int code) {
        Process* p = current();
        kill_process(p, code);
        exit_thread(code);
    }

    // ---- threads ---------------------------------------------------------------

    int create_thread(uint64_t entry, uint64_t a, uint64_t b) {
        Process* p = current();
        if (entry >= arch::kUserEnd)
            return -BOS_EINVAL;                 // the CPU would fault in the kernel
        // Unjoined threads keep their entry, so count those too.
        int count = 0;
        sched::find([&](sched::Thread& t) { count += t.process == p; return false; });
        if (count >= kMaxThreads)
            return -BOS_EAGAIN;
        int slot = __builtin_ctzll(~p->stack_slots);

        int error = enough_memory(kUserStackSize / mm::kPageSize + 16) ? alloc_stack(slot) : -BOS_ENOMEM;
        if (error)
            return error;
        // 8 below the top: where a function expects to find its return address.
        sched::Thread* t = sched::create_user_thread(p, entry, stack_top(slot) - 8, a, b);
        if (!t) {
            free_stack(slot);
            return -BOS_ENOMEM;
        }
        t->stack_slot = slot;
        p->stack_slots |= 1ull << slot;
        p->live_threads++;
        return t->id;
    }

    int join_thread(int id, int* result) {
        arch::InterruptsOff guard;
        for (;;) {
            // Look it up every time: another thread may have joined it meanwhile.
            sched::Thread* t = sched::find([&](sched::Thread& t) {
                return t.id == id && t.process == current();
            });
            if (!t)
                return -BOS_ESRCH;
            if (t == sched::current())
                return -BOS_EINVAL;
            if (t->state == sched::State::Exited) {
                *result = t->result;
                sched::destroy_thread(t);
                return 0;
            }
            if (!sched::block(t, sched::kNever))
                return -BOS_EINTR;
        }
    }

    void exit_thread(int result) {
        // They are off if we were killed or crashed, but closing files can take a while
        // and the disk driver needs the clock.
        __asm__ volatile ("sti");
        sched::Thread* t = sched::current();
        Process* p = t->process;
        t->result = result;
        if (p->live_threads == 1) {
            if (!p->killed)
                kill_process(p, result);        // the last thread simply ended
            finish_process();
        } else {
            free_stack(t->stack_slot);
            p->stack_slots &= ~(1ull << t->stack_slot);
            sched::wake(t);                     // whoever joins us
        }
        p->live_threads--;
        sched::exit_current();
    }

    // ---- display ---------------------------------------------------------------

    bool display_is_taken() { return g_display_owner && g_display_owner != current(); }

    int claim_display() {
        if (display_is_taken())
            return -BOS_EBUSY;
        if (!g_display_owner) {
            g_display_owner = current();
            input::set_pointer_area(g_Framebuffer->width(), g_Framebuffer->height());
        }
        return 0;
    }

    int map_framebuffer() {
        int error = claim_display();
        if (error || current()->framebuffer_mapped)
            return error;
        // Device memory, not RAM: borrowed, so vmm_destroy_space() leaves it.
        if (!mm::vmm_map(kUserFramebuffer, framebuffer_first_page(), framebuffer_mapped_size(),
                         mm::kMapWrite | mm::kMapUser | mm::kMapBorrowed))
            return -BOS_ENOMEM;
        current()->framebuffer_mapped = true;
        console::set_visible(false);
        return 0;
    }

    // ---- interrupts ------------------------------------------------------------

    void on_fault(const arch::InterruptFrame* f, const char* name) {
        uint64_t address = arch::read_cr2();
        console::fresh_line();
        report("%s crashed: %s at %lx", current()->name, name, f->rip);
        if (f->vector == 14)
            report(", %s address %lx", (f->error_code & 16) ? "executing" :
                   (f->error_code & 2) ? "writing" : "reading", address);
        report("\n");
        exit(kExitKilled);
    }

    void before_return_to_user() {
        // Off until iretq, so no wake-up can slip in after the last check.
        __asm__ volatile ("cli");
        sched::yield_if_needed();
        if (sched::killed())
            exit_thread(current()->exit_code);
    }
}
