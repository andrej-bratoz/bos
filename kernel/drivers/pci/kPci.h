#pragma once
#include <stdint.h>

// PCI: how the CPU finds out which devices are there. Every device function has
// 256 bytes of "configuration space" that say what it is and where its registers are.
namespace kernel::pci {
    struct Address {
        uint8_t bus, device, function;
    };

    uint32_t read(Address a, uint8_t offset);               // offset: a multiple of 4
    void     write(Address a, uint8_t offset, uint32_t value);

    // Offsets in configuration space
    constexpr uint8_t kCommand = 0x04;
    constexpr uint8_t kClass   = 0x08;      // class, subclass, interface, revision
    constexpr uint8_t kBar0    = 0x10;      // six base address registers, 4 bytes each

    // Bits in the command register
    constexpr uint32_t kCommandMemory       = 1u << 1;      // react to memory accesses
    constexpr uint32_t kCommandBusMaster    = 1u << 2;      // may access RAM itself (DMA)
    constexpr uint32_t kCommandNoInterrupts = 1u << 10;

    // Finds the index-th function of a kind, e.g. (1, 6, 1) = SATA controller with AHCI.
    bool find(uint8_t device_class, uint8_t subclass, uint8_t interface, int index, Address* out);

    // Where in configuration space the capability with this id starts; 0 if none.
    constexpr uint8_t kCapabilityMsi = 0x05;
    uint8_t find_capability(Address a, uint8_t id);

    // Makes the device signal interrupts by writing `data` to `address`, as
    // arch::msi_allocate() gives them. False if it can't.
    bool enable_msi(Address a, uint64_t address, uint32_t data);
}
