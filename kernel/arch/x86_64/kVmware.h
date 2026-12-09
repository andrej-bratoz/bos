#pragma once
#include <stdint.h>
#include "arch/x86_64/kCpu.h"

// The VMware "backdoor": a magic I/O port through which a guest talks to its
// hypervisor. QEMU implements it too. Doesn't exist on real hardware.
namespace kernel::arch {
    constexpr uint32_t kVmwareMagic = 0x564D5868;
    constexpr uint16_t kVmwarePort  = 0x5658;
    constexpr uint32_t kVmwareGetVersion = 10;

    struct VmwareResult { uint32_t eax, ebx, ecx, edx; };

    inline VmwareResult vmware_call(uint32_t command, uint32_t argument) {
        VmwareResult r;
        __asm__ volatile ("inl %%dx, %%eax"
                          : "=a"(r.eax), "=b"(r.ebx), "=c"(r.ecx), "=d"(r.edx)
                          : "a"(kVmwareMagic), "b"(argument), "c"(command), "d"((uint32_t)kVmwarePort)
                          : "memory");
        return r;
    }

    inline bool vmware_available() {
        bool virtual_machine = cpuid(1).ecx & (1u << 31);
        return virtual_machine && vmware_call(kVmwareGetVersion, ~0u).ebx == kVmwareMagic;
    }
}
