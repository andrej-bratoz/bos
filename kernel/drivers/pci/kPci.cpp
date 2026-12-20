#include "drivers/pci/kPci.h"
#include "arch/x86_64/io.h"

namespace {
    constexpr uint16_t kConfigAddress = 0xCF8;
    constexpr uint16_t kConfigData    = 0xCFC;

    void select(kernel::pci::Address a, uint8_t offset) {
        outl(kConfigAddress, 1u << 31 | (uint32_t)a.bus << 16 | (uint32_t)a.device << 11 |
                             (uint32_t)a.function << 8 | (offset & 0xFC));
    }
}

namespace kernel::pci {
    uint32_t read(Address a, uint8_t offset) {
        select(a, offset);
        return inl(kConfigData);
    }

    void write(Address a, uint8_t offset, uint32_t value) {
        select(a, offset);
        outl(kConfigData, value);
    }

    bool find(uint8_t device_class, uint8_t subclass, uint8_t interface, int index, Address* out) {
        const uint32_t wanted = (uint32_t)device_class << 16 | (uint32_t)subclass << 8 | interface;
        // Simply try every address there can be. Reading one that is empty gives all ones.
        for (int bus = 0; bus < 256; bus++) {
            for (int device = 0; device < 32; device++) {
                for (int function = 0; function < 8; function++) {
                    Address a = { (uint8_t)bus, (uint8_t)device, (uint8_t)function };
                    if ((read(a, 0) & 0xFFFF) == 0xFFFF) {
                        if (function == 0)
                            break;          // no device at all
                        continue;
                    }
                    if (read(a, kClass) >> 8 == wanted && index-- == 0) {
                        *out = a;
                        return true;
                    }
                    bool more_functions = read(a, 0x0C) & 1u << 23;
                    if (function == 0 && !more_functions)
                        break;
                }
            }
        }
        return false;
    }
}
