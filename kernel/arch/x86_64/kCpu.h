#pragma once
#include <stdint.h>

// Small wrappers around privileged x86_64 instructions.
namespace kernel::arch {
    // Control registers
    constexpr uint64_t kCr0WriteProtect = 1ull << 16;   // ring 0 also obeys read-only pages
    constexpr uint64_t kCr4La57         = 1ull << 12;   // 5-level paging active

    inline uint64_t read_cr0()  { uint64_t v; __asm__ volatile ("mov %%cr0, %0" : "=r"(v)); return v; }
    // After a page fault: the address that was accessed.
    inline uint64_t read_cr2()  { uint64_t v; __asm__ volatile ("mov %%cr2, %0" : "=r"(v)); return v; }
    inline uint64_t read_cr3()  { uint64_t v; __asm__ volatile ("mov %%cr3, %0" : "=r"(v)); return v; }
    inline uint64_t read_cr4()  { uint64_t v; __asm__ volatile ("mov %%cr4, %0" : "=r"(v)); return v; }
    inline void write_cr0(uint64_t v) { __asm__ volatile ("mov %0, %%cr0" : : "r"(v) : "memory"); }
    inline void write_cr4(uint64_t v) { __asm__ volatile ("mov %0, %%cr4" : : "r"(v) : "memory"); }
    // Loading CR3 switches to another set of page tables (and flushes the TLB).
    inline void write_cr3(uint64_t v) { __asm__ volatile ("mov %0, %%cr3" : : "r"(v) : "memory"); }

    // Forget the cached translation (TLB entry) for one virtual address.
    inline void invlpg(uint64_t virt) { __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory"); }

    // RFLAGS.IF: does the CPU accept hardware interrupts right now?
    inline bool interrupts_enabled() {
        uint64_t flags;
        __asm__ volatile ("pushfq; pop %0" : "=r"(flags));
        return flags & (1u << 9);
    }

    // Keeps hardware interrupts out while it exists, then restores the old state.
    class InterruptsOff {
    public:
        InterruptsOff() : m_were_on(interrupts_enabled()) { __asm__ volatile ("cli" : : : "memory"); }
        ~InterruptsOff() { if (m_were_on) __asm__ volatile ("sti" : : : "memory"); }
        InterruptsOff(const InterruptsOff&) = delete;
        InterruptsOff& operator=(const InterruptsOff&) = delete;
    private:
        bool m_were_on;
    };

    // Model-specific registers
    constexpr uint32_t kMsrApicBase = 0x1B;
    constexpr uint32_t kMsrEfer     = 0xC0000080;
    constexpr uint64_t kEferNxe     = 1ull << 11;       // allow the No-Execute bit in page tables

    inline uint64_t rdmsr(uint32_t msr) {
        uint32_t lo, hi;
        __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
        return ((uint64_t)hi << 32) | lo;
    }
    inline void wrmsr(uint32_t msr, uint64_t v) {
        __asm__ volatile ("wrmsr" : : "c"(msr), "a"((uint32_t)v), "d"((uint32_t)(v >> 32)));
    }

    struct CpuidResult { uint32_t eax, ebx, ecx, edx; };
    inline CpuidResult cpuid(uint32_t leaf) {
        CpuidResult r;
        __asm__ volatile ("cpuid" : "=a"(r.eax), "=b"(r.ebx), "=c"(r.ecx), "=d"(r.edx) : "a"(leaf), "c"(0));
        return r;
    }
}
