#include "drivers/disk/kAhci.h"
#include "drivers/pci/kPci.h"
#include "drivers/timer/kTimer.h"
#include "lib/kStdIO.h"
#include "base/cstring.h"
#include "mm/kMemory.h"
#include "mm/kPmm.h"
#include "mm/kVmm.h"

// How a command gets to the disk: we describe it in RAM (command header -> command
// table -> where the data goes), set a bit in the port's `command_issue` register, and
// the controller does the rest, copying the data to or from RAM by itself (DMA).
// All addresses the controller sees are physical.
namespace {
    using namespace kernel;

    // ---- registers (AHCI specification 1.3.1, chapter 3) ------------------------

    struct PortRegisters {
        uint32_t command_list, command_list_high;
        uint32_t received_fis, received_fis_high;
        uint32_t interrupt_status;
        uint32_t interrupt_enable;
        uint32_t command;
        uint32_t reserved0;
        uint32_t task_file;             // the drive's status and error bytes
        uint32_t signature;             // what kind of drive
        uint32_t sata_status;
        uint32_t sata_control;
        uint32_t sata_error;
        uint32_t sata_active;
        uint32_t command_issue;         // bit n: command slot n is waiting or running
        uint32_t reserved1[17];
    };
    static_assert(sizeof(PortRegisters) == 0x80);

    struct ControllerRegisters {
        uint32_t capabilities;
        uint32_t control;
        uint32_t interrupt_status;
        uint32_t ports_implemented;     // bit n: port n exists
        uint32_t version;
        uint32_t coalescing[2];
        uint32_t enclosure[2];
        uint32_t capabilities2;
        uint32_t handoff;               // who owns the controller, the firmware or us
        uint32_t reserved[53];
        PortRegisters ports[32];
    };
    static_assert(sizeof(ControllerRegisters) == 0x1100);

    constexpr uint32_t kCap64Bit       = 1u << 31;
    constexpr uint32_t kCap2Handoff    = 1u << 0;
    constexpr uint32_t kControlAhci    = 1u << 31;
    constexpr uint32_t kHandoffBios    = 1u << 0;
    constexpr uint32_t kHandoffOs      = 1u << 1;

    constexpr uint32_t kCmdStart       = 1u << 0;   // process commands
    constexpr uint32_t kCmdReceive     = 1u << 4;   // store what the drive sends
    constexpr uint32_t kCmdReceiving   = 1u << 14;
    constexpr uint32_t kCmdRunning     = 1u << 15;
    constexpr uint32_t kIntFatal       = 0x78000000;    // task file, bus and interface errors
    constexpr uint32_t kStatusBusy     = 0x80 | 0x08;   // busy, or wants to transfer data
    constexpr uint32_t kStatusError    = 0x01;
    constexpr uint32_t kSignatureDisk  = 0x00000101;    // not a CD drive or port multiplier
    constexpr uint32_t kLinkUp         = 3;

    // ---- structures in RAM (chapter 4) ------------------------------------------

    struct CommandHeader {
        uint16_t flags;                 // length of the FIS in 4-byte units, bit 6 = write
        uint16_t region_count;
        volatile uint32_t bytes_done;
        uint32_t table, table_high;
        uint32_t reserved[4];
    };
    static_assert(sizeof(CommandHeader) == 32);

    struct CommandTable {
        uint8_t  fis[64];               // the command itself, as sent over the cable
        uint8_t  atapi[16];
        uint8_t  reserved[48];
        struct {
            uint32_t address, address_high;
            uint32_t reserved;
            uint32_t last_byte;         // size - 1
        } regions[1];
    };

    // Everything one port needs, in one page. The specification wants the list on a
    // 1 KiB boundary, received FISes on 256 bytes and tables on 128.
    struct PortMemory {
        CommandHeader headers[32];      // we only use the first
        uint8_t       received[256];
        CommandTable  table;
    };
    static_assert(sizeof(PortMemory) <= mm::kPageSize);

    constexpr uint8_t kAtaRead     = 0x25;      // READ DMA EXT
    constexpr uint8_t kAtaWrite    = 0x35;      // WRITE DMA EXT
    constexpr uint8_t kAtaFlush    = 0xEA;      // FLUSH CACHE EXT
    constexpr uint8_t kAtaIdentify = 0xEC;

    // Data goes through a buffer of our own: the caller's may be in a program's
    // memory, where pages that look consecutive are scattered over RAM.
    constexpr uint32_t kBufferPages   = 16;
    constexpr uint32_t kBufferBytes   = kBufferPages * mm::kPageSize;
    constexpr uint32_t kBufferSectors = kBufferBytes / fs::kSectorSize;

    constexpr uint64_t kPortTimeoutMs    = 1000;
    constexpr uint64_t kCommandTimeoutMs = 10000;   // a sleeping disk first has to spin up

    template <typename Condition>
    bool wait_until(Condition condition, uint64_t timeout_ms) {
        uint64_t end = timer::uptime_ms() + timeout_ms;
        while (!condition()) {
            if (timer::uptime_ms() > end)
                return condition();
            __asm__ volatile ("pause");
        }
        return true;
    }

    uint32_t low(uint64_t address)  { return (uint32_t)address; }
    uint32_t high(uint64_t address) { return (uint32_t)(address >> 32); }

    class Disk final : public fs::BlockDevice {
    public:
        // False if there is no usable disk on this port.
        bool init(volatile PortRegisters* port, bool dma64) {
            m_port = port;
            if ((port->sata_status & 0xF) != kLinkUp || port->signature != kSignatureDisk)
                return false;
            uint64_t memory = mm::pmm_alloc_page();
            uint64_t buffer = mm::pmm_alloc_pages(kBufferPages);
            bool usable = memory && buffer && (dma64 || (!high(memory) && !high(buffer + kBufferBytes)));
            if (usable) {
                m_memory = (PortMemory*)mm::phys_to_virt(memory);
                m_buffer = (uint8_t*)mm::phys_to_virt(buffer);
                m_buffer_phys = buffer;
                memset(m_memory, 0, sizeof(*m_memory));
                usable = stop();
                if (usable) {
                    port->command_list = low(memory);
                    port->command_list_high = high(memory);
                    port->received_fis = low(memory + offsetof(PortMemory, received));
                    port->received_fis_high = high(memory + offsetof(PortMemory, received));
                    port->interrupt_enable = 0;         // we poll
                    usable = start() && identify();
                    if (!usable && !stop())
                        return false;       // it may still write there: don't reuse the memory
                }
            }
            if (!usable) {
                if (memory)
                    mm::pmm_free_page(memory);
                if (buffer)
                    mm::pmm_free_pages(buffer, kBufferPages);
            }
            return usable;
        }

        const char* model() const { return m_model; }
        uint64_t sector_count() const override { return m_sectors; }

        bool read(uint64_t sector, uint32_t count, void* out) override {
            if (!in_range(sector, count))
                return false;
            for (uint8_t* p = (uint8_t*)out; count > 0;) {
                uint32_t n = count < kBufferSectors ? count : kBufferSectors;
                if (!run(kAtaRead, sector, n, n * fs::kSectorSize, false))
                    return false;
                memcpy(p, m_buffer, n * fs::kSectorSize);
                p += n * fs::kSectorSize;
                sector += n;
                count -= n;
            }
            return true;
        }

        bool write(uint64_t sector, uint32_t count, const void* data) override {
            if (!in_range(sector, count))
                return false;
            for (const uint8_t* p = (const uint8_t*)data; count > 0;) {
                uint32_t n = count < kBufferSectors ? count : kBufferSectors;
                memcpy(m_buffer, p, n * fs::kSectorSize);
                if (!run(kAtaWrite, sector, n, n * fs::kSectorSize, true))
                    return false;
                p += n * fs::kSectorSize;
                sector += n;
                count -= n;
            }
            return true;
        }

        bool flush() override { return run(kAtaFlush, 0, 0, 0, false); }

    private:
        bool in_range(uint64_t sector, uint32_t count) const {
            return sector <= m_sectors && count <= m_sectors - sector;
        }

        bool stop() {
            m_port->command = m_port->command & ~kCmdStart;
            if (!wait_until([&] { return !(m_port->command & kCmdRunning); }, kPortTimeoutMs))
                return false;
            m_port->command = m_port->command & ~kCmdReceive;
            return wait_until([&] { return !(m_port->command & kCmdReceiving); }, kPortTimeoutMs);
        }

        bool start() {
            m_port->sata_error = ~0u;           // writing ones clears
            m_port->interrupt_status = ~0u;
            m_port->command = m_port->command | kCmdReceive;
            if (!wait_until([&] { return !(m_port->task_file & kStatusBusy); }, kPortTimeoutMs))
                return false;
            m_port->command = m_port->command | kCmdStart;
            return true;
        }

        // Runs one command, with data in or from m_buffer, and waits for it.
        bool run(uint8_t command, uint64_t sector, uint32_t count, uint32_t bytes, bool to_disk) {
            if (m_failed)
                return false;
            CommandTable& table = m_memory->table;
            memset(table.fis, 0, sizeof(table.fis));
            table.fis[0]  = 0x27;               // register FIS, host to device
            table.fis[1]  = 0x80;               // it holds a command
            table.fis[2]  = command;
            table.fis[4]  = (uint8_t)sector;
            table.fis[5]  = (uint8_t)(sector >> 8);
            table.fis[6]  = (uint8_t)(sector >> 16);
            table.fis[7]  = 0x40;               // sector numbers, not cylinder/head/sector
            table.fis[8]  = (uint8_t)(sector >> 24);
            table.fis[9]  = (uint8_t)(sector >> 32);
            table.fis[10] = (uint8_t)(sector >> 40);
            table.fis[12] = (uint8_t)count;
            table.fis[13] = (uint8_t)(count >> 8);
            table.regions[0] = { low(m_buffer_phys), high(m_buffer_phys), 0, bytes - 1 };

            uint64_t table_phys = mm::virt_to_phys(&table);
            CommandHeader& header = m_memory->headers[0];
            header.flags = 5 | (to_disk ? 1 << 6 : 0);
            header.region_count = bytes ? 1 : 0;
            header.bytes_done = 0;
            header.table = low(table_phys);
            header.table_high = high(table_phys);

            m_port->interrupt_status = ~0u;
            __asm__ volatile ("" : : : "memory");       // all of the above must be in RAM first
            m_port->command_issue = 1;
            bool finished = wait_until([&] {
                return !(m_port->command_issue & 1) || (m_port->interrupt_status & kIntFatal);
            }, kCommandTimeoutMs);
            __asm__ volatile ("" : : : "memory");       // the buffer has changed behind our back

            if (finished && !(m_port->interrupt_status & kIntFatal) &&
                !(m_port->task_file & (kStatusBusy | kStatusError)) && header.bytes_done == bytes)
                return true;
            debug::SerialPrinter p;
            p.print("AHCI: command %x at sector %lu failed, status %x, interrupts %x\n",
                    command, sector, m_port->task_file, m_port->interrupt_status);
            // Restarting the port forgets the command. If not even that works, give up on
            // the disk, so that a late transfer can't end up in someone else's data.
            m_failed = !stop() || !start();
            return false;
        }

        bool identify() {
            if (!run(kAtaIdentify, 0, 0, fs::kSectorSize, false))
                return false;
            const uint16_t* id = (const uint16_t*)m_buffer;
            bool lba48 = id[83] & 1 << 10;
            bool large_sectors = (id[106] & 0xC000) == 0x4000 && (id[106] & 1 << 12);
            if (!lba48 || large_sectors)
                return false;
            memcpy(&m_sectors, &id[100], sizeof(m_sectors));
            // Text has the two characters of each word swapped, and spaces at the end.
            int length = 0;
            for (int i = 0; i < 40; i++) {
                m_model[i] = (char)(id[27 + i / 2] >> (i % 2 ? 0 : 8));
                if (m_model[i] != ' ')
                    length = i + 1;
            }
            m_model[length] = '\0';
            return true;
        }

        volatile PortRegisters* m_port = nullptr;
        PortMemory* m_memory = nullptr;
        uint8_t*    m_buffer = nullptr;
        uint64_t    m_buffer_phys = 0;
        uint64_t    m_sectors = 0;
        bool        m_failed = false;
        char        m_model[41] = "";
    };

    constexpr int kMaxDisks = 8;
    Disk* g_disks[kMaxDisks];
    int   g_disk_count;

    void init_controller(pci::Address address) {
        uint32_t command = pci::read(address, pci::kCommand) & 0xFFFF;      // the rest is status bits
        pci::write(address, pci::kCommand, command | pci::kCommandMemory | pci::kCommandBusMaster |
                                           pci::kCommandNoInterrupts);
        uint32_t base = pci::read(address, pci::kBar0 + 5 * 4) & ~0xFu;
        if (!base)
            return;
        auto* hba = (volatile ControllerRegisters*)mm::vmm_map_mmio(base, sizeof(ControllerRegisters));

        if (hba->capabilities2 & kCap2Handoff) {
            hba->handoff = hba->handoff | kHandoffOs;
            wait_until([&] { return !(hba->handoff & kHandoffBios); }, kPortTimeoutMs);
        }
        hba->control = hba->control | kControlAhci;

        for (int i = 0; i < 32 && g_disk_count < kMaxDisks; i++) {
            if (!(hba->ports_implemented & 1u << i))
                continue;
            Disk* disk = new Disk;
            if (!disk->init(&hba->ports[i], hba->capabilities & kCap64Bit)) {
                delete disk;
                continue;
            }
            g_disks[g_disk_count++] = disk;
            debug::SerialPrinter p;
            p.print("AHCI: port %d: %s, %lu MiB\n", i, disk->model(),
                    disk->sector_count() / (1024 * 1024 / fs::kSectorSize));
        }
    }
}

namespace kernel::ahci {
    void init() {
        pci::Address address;
        for (int i = 0; pci::find(0x01, 0x06, 0x01, i, &address); i++)
            init_controller(address);
    }

    int disk_count() { return g_disk_count; }
    fs::BlockDevice& disk(int index) { return *g_disks[index]; }
}
