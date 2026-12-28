#include "drivers/disk/kAhci.h"
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kIrq.h"
#include "drivers/pci/kPci.h"
#include "drivers/timer/kTimer.h"
#include "lib/kStdIO.h"
#include "base/cstring.h"
#include "mm/kMemory.h"
#include "mm/kPmm.h"
#include "mm/kVmm.h"
#include "proc/kMutex.h"
#include "proc/kSched.h"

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
    constexpr uint32_t kControlInterrupts = 1u << 1;
    constexpr uint32_t kCap2Handoff    = 1u << 0;
    constexpr uint32_t kControlAhci    = 1u << 31;
    constexpr uint32_t kHandoffBios    = 1u << 0;
    constexpr uint32_t kHandoffOs      = 1u << 1;

    constexpr uint32_t kCmdStart       = 1u << 0;   // process commands
    constexpr uint32_t kCmdReceive     = 1u << 4;   // store what the drive sends
    constexpr uint32_t kCmdReceiving   = 1u << 14;
    constexpr uint32_t kCmdRunning     = 1u << 15;
    constexpr uint32_t kIntFatal       = 0x78000000;    // task file, bus and interface errors
    constexpr uint32_t kIntDone        = 0x0000002F;    // the drive answered, or the data moved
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
        // False if there is no usable disk on this port. With `interrupts`, the
        // controller's MSI is set up: wait for those instead of polling.
        bool init(volatile PortRegisters* port, bool dma64, bool interrupts) {
            m_interrupts = interrupts;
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
                    port->interrupt_enable = interrupts ? kIntDone | kIntFatal : 0;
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
        volatile PortRegisters* port() const { return m_port; }

        // From the interrupt handler: what the port reported, which it then forgets.
        void on_interrupt(uint32_t status) {
            m_events = m_events | status;
            sched::wake(this);
        }
        uint32_t sector_size() const override { return m_sector_size; }
        uint64_t sector_count() const override { return m_sectors; }

        bool read(uint64_t sector, uint32_t count, void* out) override {
            MutexGuard guard(m_lock);
            if (!in_range(sector, count))
                return false;
            uint32_t per_buffer = kBufferBytes / m_sector_size;
            for (uint8_t* p = (uint8_t*)out; count > 0;) {
                uint32_t n = count < per_buffer ? count : per_buffer;
                if (!run(kAtaRead, sector, n, n * m_sector_size, false))
                    return false;
                memcpy(p, m_buffer, n * m_sector_size);
                p += n * m_sector_size;
                sector += n;
                count -= n;
            }
            return true;
        }

        bool write(uint64_t sector, uint32_t count, const void* data) override {
            MutexGuard guard(m_lock);
            if (!in_range(sector, count))
                return false;
            uint32_t per_buffer = kBufferBytes / m_sector_size;
            for (const uint8_t* p = (const uint8_t*)data; count > 0;) {
                uint32_t n = count < per_buffer ? count : per_buffer;
                memcpy(m_buffer, p, n * m_sector_size);
                if (!run(kAtaWrite, sector, n, n * m_sector_size, true))
                    return false;
                p += n * m_sector_size;
                sector += n;
                count -= n;
            }
            return true;
        }

        bool flush() override {
            MutexGuard guard(m_lock);
            return run(kAtaFlush, 0, 0, 0, false);
        }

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
            m_events = 0;
            __asm__ volatile ("" : : : "memory");       // all of the above must be in RAM first
            m_port->command_issue = 1;
            bool finished = wait_for_command();
            __asm__ volatile ("" : : : "memory");       // the buffer has changed behind our back

            if (finished && !(events() & kIntFatal) &&
                !(m_port->task_file & (kStatusBusy | kStatusError)) && header.bytes_done == bytes)
                return true;
            debug::SerialPrinter p;
            p.print("AHCI: command %x at sector %lu failed, status %x, interrupts %x\n",
                    command, sector, m_port->task_file, events());
            // Restarting the port forgets the command. If not even that works, give up on
            // the disk, so that a late transfer can't end up in someone else's data.
            m_failed = !stop() || !start();
            return false;
        }

        // What the port reported since the command was issued: the interrupt
        // handler takes it out of the register, so look in both places.
        uint32_t events() const { return m_events | m_port->interrupt_status; }

        // Until the command is done or failed. Other threads run meanwhile, if the
        // controller can interrupt; if not, the CPU polls.
        bool wait_for_command() {
            auto done = [&] { return !(m_port->command_issue & 1) || (events() & kIntFatal); };
            if (!m_interrupts)
                return wait_until(done, kCommandTimeoutMs);
            uint64_t deadline = timer::uptime_ms() + kCommandTimeoutMs;
            arch::InterruptsOff guard;              // no interrupt between the check and block()
            while (!done()) {
                if (timer::uptime_ms() >= deadline)
                    return done();
                // A process being killed can't block. The transfer goes on all the
                // same, into our buffer, so wait for it anyway, letting others run.
                if (!sched::block(this, deadline) && sched::killed())
                    sched::yield();
            }
            return true;
        }

        bool identify() {
            if (!run(kAtaIdentify, 0, 0, fs::kSectorSize, false))
                return false;
            const uint16_t* id = (const uint16_t*)m_buffer;
            bool lba48 = id[83] & 1 << 10;
            if (!lba48)
                return false;
            // Word 106 says if words 117-118 give a sector size other than 512, in words.
            m_sector_size = fs::kSectorSize;
            if ((id[106] & 0xC000) == 0x4000 && (id[106] & 1 << 12)) {
                uint32_t words = id[117] | (uint32_t)id[118] << 16;
                m_sector_size = words * 2;
                if (m_sector_size < 512 || m_sector_size > 4096 || (m_sector_size & (m_sector_size - 1)))
                    return false;
            }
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
        Mutex       m_lock;                 // one command at a time
        bool        m_interrupts = false;
        volatile uint32_t m_events = 0;
        PortMemory* m_memory = nullptr;
        uint8_t*    m_buffer = nullptr;
        uint64_t    m_buffer_phys = 0;
        uint64_t    m_sectors = 0;
        uint32_t    m_sector_size = fs::kSectorSize;
        bool        m_failed = false;
        char        m_model[41] = "";
    };

    constexpr int kMaxDisks = 8;
    Disk* g_disks[kMaxDisks];
    int   g_disk_count;

    constexpr int kMaxControllers = 4;
    volatile ControllerRegisters* g_controllers[kMaxControllers];
    int   g_controller_count;

    // One MSI for all controllers: rare enough to look at every one.
    void on_interrupt() {
        for (int i = 0; i < g_disk_count; i++) {
            if (!g_disks[i]->port())
                continue;                       // still in init()
            uint32_t status = g_disks[i]->port()->interrupt_status;
            if (status) {
                g_disks[i]->port()->interrupt_status = status;     // writing ones clears
                g_disks[i]->on_interrupt(status);
            }
        }
        for (int i = 0; i < g_controller_count; i++)
            g_controllers[i]->interrupt_status = g_controllers[i]->interrupt_status;
    }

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

        // Interrupts, if this controller can send messages (and there is a Local APIC).
        static bool msi_ready;
        static uint64_t msi_address;
        static uint32_t msi_data;
        if (!msi_ready)
            msi_ready = arch::msi_allocate(on_interrupt, &msi_address, &msi_data);
        bool interrupts = msi_ready && g_controller_count < kMaxControllers &&
                          pci::enable_msi(address, msi_address, msi_data);
        if (interrupts) {
            g_controllers[g_controller_count++] = hba;
            hba->interrupt_status = hba->interrupt_status;
            hba->control = hba->control | kControlInterrupts;
        }
        debug::SerialPrinter p;
        p.print("AHCI: controller %u:%u.%u, %s\n", address.bus, address.device, address.function,
                interrupts ? "interrupts by MSI" : "no MSI, polling");

        for (int i = 0; i < 32 && g_disk_count < kMaxDisks; i++) {
            if (!(hba->ports_implemented & 1u << i))
                continue;
            // On the list before init(), which already waits for interrupts.
            Disk* disk = new Disk;
            {
                arch::InterruptsOff guard;      // the handler walks the list
                g_disks[g_disk_count++] = disk;
            }
            if (!disk->init(&hba->ports[i], hba->capabilities & kCap64Bit, interrupts)) {
                {
                    arch::InterruptsOff guard;
                    g_disk_count--;
                }
                delete disk;
                continue;
            }
            p.print("AHCI: port %d: %s, %lu MiB\n", i, disk->model(),
                    disk->sector_count() / (1024 * 1024 / disk->sector_size()));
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
