#include "arch/x86_64/kIdt.h"
#include "arch/x86_64/kGdt.h"
#include "arch/x86_64/kUserCopy.h"
#include "core/kPanic.h"
#include "mm/kVmm.h"
#include "proc/kProcess.h"

extern "C" const uint64_t isr_stub_table[256];

namespace {
    struct __attribute__((packed)) IdtEntry {
        uint16_t offset_low;
        uint16_t selector;
        uint8_t  ist;
        uint8_t  type_attr;     // P | DPL | 0 | type (0xE = interrupt gate)
        uint16_t offset_mid;
        uint32_t offset_high;
        uint32_t reserved;
    };
    static_assert(sizeof(IdtEntry) == 16);

    struct __attribute__((packed)) Idtr {
        uint16_t limit;
        uint64_t base;
    };

    alignas(16) IdtEntry g_idt[256];
    kernel::arch::InterruptHandler g_handlers[256];

    const char* const kExceptionNames[32] = {
        "Divide Error", "Debug", "NMI", "Breakpoint", "Overflow", "BOUND Range Exceeded",
        "Invalid Opcode", "Device Not Available", "Double Fault", "Coprocessor Segment Overrun",
        "Invalid TSS", "Segment Not Present", "Stack-Segment Fault", "General Protection Fault",
        "Page Fault", "Reserved", "x87 FP Exception", "Alignment Check", "Machine Check",
        "SIMD FP Exception", "Virtualization Exception", "Control Protection", "Reserved",
        "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Hypervisor Injection",
        "VMM Communication", "Security Exception", "Reserved",
    };

    void set_gate(uint8_t vector, uint64_t handler, uint8_t ist, uint8_t dpl) {
        IdtEntry& e = g_idt[vector];
        e.offset_low  = handler & 0xFFFF;
        e.selector    = kernel::arch::kKernelCode;
        e.ist         = ist;
        e.type_attr   = 0x80 | (dpl << 5) | 0xE;
        e.offset_mid  = (handler >> 16) & 0xFFFF;
        e.offset_high = handler >> 32;
        e.reserved    = 0;
    }

    bool from_user(const kernel::arch::InterruptFrame* f) { return (f->cs & 3) == 3; }

    // An exception that is the running program's own fault: end the program,
    // not the kernel. NMI, double fault and machine check are never its fault.
    bool caused_by_user(const kernel::arch::InterruptFrame* f) {
        return from_user(f) && f->vector < 32 && f->vector != 2 && f->vector != 8 && f->vector != 18;
    }

    [[noreturn]] void dump_and_panic(kernel::arch::InterruptFrame* f) {
        uint64_t cr2, cr3;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));

        kernel::PanicPrinter p;
        const char* name = f->vector < 32 ? kExceptionNames[f->vector] : "Unhandled interrupt";
        p.print("\n* KERNEL PANIC! *\nCPU exception %lu: %s (error code 0x%lx)\n",
                f->vector, name, f->error_code);
        p.print("RIP=%016lx  CS=%04lx  RFLAGS=%016lx\n", f->rip, f->cs, f->rflags);
        p.print("RSP=%016lx  SS=%04lx  CR2=%016lx  CR3=%016lx\n", f->rsp, f->ss, cr2, cr3);
        p.print("RAX=%016lx RBX=%016lx RCX=%016lx RDX=%016lx\n", f->rax, f->rbx, f->rcx, f->rdx);
        p.print("RSI=%016lx RDI=%016lx RBP=%016lx\n", f->rsi, f->rdi, f->rbp);
        p.print("R8 =%016lx R9 =%016lx R10=%016lx R11=%016lx\n", f->r8, f->r9, f->r10, f->r11);
        p.print("R12=%016lx R13=%016lx R14=%016lx R15=%016lx\n", f->r12, f->r13, f->r14, f->r15);
        if ((f->vector == 8 || f->vector == 14) && kernel::mm::vmm_is_stack_guard(cr2))
            p.print("Kernel stack overflow: CR2 is in the guard below a kernel stack\n");
        if (f->vector == 14) {
            p.print("Page fault: %s, %s, %s mode%s\n",
                    (f->error_code & 1) ? "protection violation" : "page not present",
                    (f->error_code & 2) ? "write" : "read",
                    (f->error_code & 4) ? "user" : "kernel",
                    (f->error_code & 16) ? ", instruction fetch" : "");
        }
        kernel::kPanic("System halted.\n");
    }
}

extern "C" void isr_dispatch(kernel::arch::InterruptFrame* frame) {
    // The kernel touched a program's memory that isn't there: the copy fails
    // with -BOS_EFAULT instead. (Demand paging would map the page here first.)
    if (frame->vector == 14 && !from_user(frame) && kernel::arch::fix_user_copy_fault(frame))
        return;
    if (auto h = g_handlers[frame->vector]) {
        h(frame);
    } else if (caused_by_user(frame)) {
        kernel::proc::on_fault(frame, kExceptionNames[frame->vector]);
    } else {
        dump_and_panic(frame);
    }
    if (from_user(frame))
        kernel::proc::before_return_to_user();
}

namespace kernel::arch {
    void idt_init() {
        for (int v = 0; v < 256; v++) {
            uint8_t ist = (v == 8) ? kIstDoubleFault : 0;
            set_gate(v, isr_stub_table[v], ist, 0);
        }
        Idtr idtr = { sizeof(g_idt) - 1, (uint64_t)g_idt };
        __asm__ volatile ("lidt %0" : : "m"(idtr) : "memory");
    }

    void idt_set_handler(uint8_t vector, InterruptHandler handler) {
        g_handlers[vector] = handler;
    }

    void idt_set_user_callable(uint8_t vector, bool callable) {
        set_gate(vector, isr_stub_table[vector], vector == 8 ? kIstDoubleFault : 0, callable ? 3 : 0);
    }
}
