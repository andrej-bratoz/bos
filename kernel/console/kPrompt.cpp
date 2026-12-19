#include "console/kPrompt.h"
#include <stddef.h>
#include "console/kConsole.h"
#include "drivers/input/kKeyboard.h"
#include "drivers/timer/kTimer.h"
#include "gfx/kDemo.h"
#include "mm/kHeap.h"
#include "mm/kMemory.h"
#include "mm/kPmm.h"

extern kernel::Framebuffer* g_Framebuffer;

namespace {
    using namespace kernel;
    using console::print;

    constexpr size_t kMaxLine = 128;

    // Reads one line with echo. Returns without the newline, always terminated.
    void read_line(char (&line)[kMaxLine]) {
        size_t length = 0;
        for (;;) {
            input::KeyEvent e = input::keyboard_read();
            if (!e.pressed)
                continue;
            if (e.key == input::Key::Enter) {
                console::putc('\n');
                line[length] = '\0';
                return;
            }
            if (e.key == input::Key::Backspace && length > 0) {
                length--;
                print("\b \b");
            } else if (e.key == input::Key::Char && !e.ctrl && !e.alt && length < kMaxLine - 1) {
                line[length++] = e.ch;
                console::putc(e.ch);
            }
        }
    }

    // Strips surrounding spaces in place.
    char* trim(char* s) {
        while (*s == ' ')
            s++;
        char* end = s;
        for (char* c = s; *c; c++)
            if (*c != ' ')
                end = c + 1;
        *end = '\0';
        return s;
    }

    char lower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }

    bool equals_ignore_case(const char* a, const char* b) {
        while (*a && lower(*a) == lower(*b)) {
            a++;
            b++;
        }
        return lower(*a) == lower(*b);
    }

    void cmd_help();

    void cmd_mem() {
        auto heap = mm::heap_stats();
        print("Physical: %lu KiB free of %lu KiB\n",
              mm::pmm_free_page_count() * mm::kPageSize / 1024,
              mm::pmm_total_pages() * mm::kPageSize / 1024);
        print("Heap:     %lu bytes used, %lu free, %lu blocks\n",
              heap.used_bytes, heap.free_bytes, heap.blocks);
    }

    void cmd_ticks() {
        uint64_t ms = timer::uptime_ms();
        print("%lu ticks at %u Hz, up %lu.%02lu s\n",
              timer::ticks(), timer::kHz, ms / 1000, ms % 1000 / 10);
    }

    void cmd_demo() {
        gfx::draw_demo(*g_Framebuffer);
        while (!input::keyboard_read().pressed)
            ;
        console::redraw();
    }

    struct Command {
        const char* name;
        const char* help;
        void (*run)();
    };

    const Command kCommands[] = {
        { "help",  "list the commands",                  cmd_help },
        { "mem",   "show memory use",                    cmd_mem },
        { "ticks", "show timer ticks and uptime",        cmd_ticks },
        { "clear", "clear the screen",                   console::clear },
        { "demo",  "graphics test, any key to go back",  cmd_demo },
    };

    void cmd_help() {
        for (const Command& c : kCommands)
            print("%s\t%s\n", c.name, c.help);
    }

    void execute(const char* name) {
        for (const Command& c : kCommands) {
            if (equals_ignore_case(name, c.name)) {
                c.run();
                return;
            }
        }
        print("Unknown command '%s'. Try 'help'.\n", name);
    }
}

namespace kernel::console {
    void run_prompt() {
        char line[kMaxLine];
        for (;;) {
            print("> ");
            read_line(line);
            char* command = trim(line);
            if (*command)
                execute(command);
        }
    }
}
