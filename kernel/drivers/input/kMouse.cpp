#include "drivers/input/kMouse.h"
#include <stdint.h>
#include "arch/x86_64/kIrq.h"
#include "arch/x86_64/kVmware.h"
#include "drivers/input/kInput.h"
#include "drivers/input/kPs2.h"
#include "drivers/timer/kTimer.h"

namespace {
    using namespace kernel;
    using namespace kernel::input;

    constexpr uint8_t kMouseIrq = 12;

    constexpr uint8_t kSetDefaults     = 0xF6;  // also stops reporting
    constexpr uint8_t kEnableReporting = 0xF4;
    constexpr uint8_t kSetSampleRate   = 0xF3;
    constexpr uint8_t kGetDeviceId     = 0xF2;
    constexpr uint8_t kIdWithWheel     = 3;

    // First byte of a packet
    constexpr uint8_t kButtonsMask = 0x07;      // same bits as BOS_BUTTON_...
    constexpr uint8_t kAlwaysOne   = 0x08;
    constexpr uint8_t kXNegative   = 0x10;
    constexpr uint8_t kYNegative   = 0x20;
    constexpr uint8_t kOverflow    = 0xC0;      // moved too fast: the deltas are garbage

    constexpr uint64_t kPacketTimeoutMs = 50;

    uint8_t  g_packet[4];
    int      g_packet_size = 3;                 // 4 with a wheel
    int      g_received;
    uint64_t g_last_byte_ms;

    // ---- absolute positions from the hypervisor (VMware mouse protocol) --------

    constexpr uint32_t kVmMouseData    = 39;    // argument: number of words to read
    constexpr uint32_t kVmMouseStatus  = 40;    // low half: words waiting
    constexpr uint32_t kVmMouseCommand = 41;

    constexpr uint32_t kVmMouseEnable   = 0x45414552;
    constexpr uint32_t kVmMouseAbsolute = 0x53424152;
    constexpr uint32_t kVmMouseVersion  = 0x3442554A;   // the first word after enabling

    constexpr uint32_t kVmWordsPerEvent = 4;
    constexpr uint32_t kVmLeft = 0x20, kVmRight = 0x10, kVmMiddle = 0x08;

    bool g_absolute;

    uint32_t vm_words_waiting() {
        uint32_t status = arch::vmware_call(kVmMouseStatus, 0).eax;
        return (status >> 16) == 0xFFFF ? 0 : status & 0xFFFF;      // all ones: error
    }

    bool vm_mouse_enable() {
        if (!arch::vmware_available())
            return false;
        arch::vmware_call(kVmMouseCommand, kVmMouseEnable);
        if (vm_words_waiting() == 0 || arch::vmware_call(kVmMouseData, 1).eax != kVmMouseVersion)
            return false;
        arch::vmware_call(kVmMouseCommand, kVmMouseAbsolute);
        return true;
    }

    void vm_mouse_read() {
        // Bounded, so a misbehaving hypervisor can't keep us in the interrupt.
        for (int i = 0; i < 256 && vm_words_waiting() >= kVmWordsPerEvent; i++) {
            arch::VmwareResult r = arch::vmware_call(kVmMouseData, kVmWordsPerEvent);
            uint8_t buttons = ((r.eax & kVmLeft)   ? BOS_BUTTON_LEFT   : 0)
                            | ((r.eax & kVmRight)  ? BOS_BUTTON_RIGHT  : 0)
                            | ((r.eax & kVmMiddle) ? BOS_BUTTON_MIDDLE : 0);
            push_mouse_position(r.ebx & 0xFFFF, r.ecx & 0xFFFF, -(int8_t)r.edx, buttons);
        }
    }

    // ---- PS/2 packets ----------------------------------------------------------

    bool set_sample_rate(uint8_t rate) {
        return ps2_command(Ps2Port::Mouse, kSetSampleRate) && ps2_command(Ps2Port::Mouse, rate);
    }

    void on_mouse_irq() {
        uint8_t byte;
        if (!ps2_read_irq(Ps2Port::Mouse, &byte))
            return;
        if (g_absolute) {
            vm_mouse_read();        // the PS/2 byte is only a doorbell
            return;
        }

        // If a byte got lost, find the start of the next packet again:
        // after a pause, or by the bit that is always set in the first byte.
        uint64_t now = timer::uptime_ms();
        if (now - g_last_byte_ms > kPacketTimeoutMs)
            g_received = 0;
        g_last_byte_ms = now;
        if (g_received == 0 && !(byte & kAlwaysOne))
            return;

        g_packet[g_received++] = byte;
        if (g_received < g_packet_size)
            return;
        g_received = 0;

        uint8_t flags = g_packet[0];
        int dx = 0, dy = 0;
        if (!(flags & kOverflow)) {             // 9-bit signed numbers, sign bits in the flags
            dx = g_packet[1] - ((flags & kXNegative) ? 256 : 0);
            dy = g_packet[2] - ((flags & kYNegative) ? 256 : 0);
        }
        int wheel = g_packet_size == 4 ? (int8_t)g_packet[3] : 0;
        // PS/2 counts up as positive y and rolling towards the user as positive wheel.
        push_mouse(dx, -dy, -wheel, flags & kButtonsMask);
    }
}

namespace kernel::input {
    bool mouse_setup() {
        if (!ps2_command(Ps2Port::Mouse, kSetDefaults))
            return false;
        // The agreed "knock" to switch on the wheel: this exact sequence of
        // sample rates. A mouse that knows it then changes its device id.
        uint8_t id;
        if (set_sample_rate(200) && set_sample_rate(100) && set_sample_rate(80) &&
            ps2_command(Ps2Port::Mouse, kGetDeviceId) && ps2_receive(Ps2Port::Mouse, &id) &&
            id == kIdWithWheel)
            g_packet_size = 4;
        if (!set_sample_rate(100) || !ps2_command(Ps2Port::Mouse, kEnableReporting))
            return false;
        g_absolute = vm_mouse_enable();
        return true;
    }

    bool mouse_is_absolute() { return g_absolute; }

    void mouse_start() { arch::irq_enable(kMouseIrq, on_mouse_irq); }
}
