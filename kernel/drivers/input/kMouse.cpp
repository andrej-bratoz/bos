#include "drivers/input/kMouse.h"
#include <stdint.h>
#include "arch/x86_64/kIrq.h"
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

    bool set_sample_rate(uint8_t rate) {
        return ps2_command(Ps2Port::Mouse, kSetSampleRate) && ps2_command(Ps2Port::Mouse, rate);
    }

    void on_mouse_irq() {
        uint8_t byte;
        if (!ps2_read_irq(Ps2Port::Mouse, &byte))
            return;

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
        return set_sample_rate(100) && ps2_command(Ps2Port::Mouse, kEnableReporting);
    }

    void mouse_start() { arch::irq_enable(kMouseIrq, on_mouse_irq); }
}
