#include "console/kPrompt.h"
#include <stddef.h>
#include <bos/error.h>
#include "console/kConsole.h"
#include "console/kLineInput.h"
#include "drivers/input/kInput.h"
#include "drivers/timer/kRtc.h"
#include "drivers/timer/kTimer.h"
#include "fs/kFat.h"
#include "gfx/kDemo.h"
#include "base/cstring.h"
#include "mm/kHeap.h"
#include "mm/kMemory.h"
#include "mm/kPmm.h"
#include "proc/kProcess.h"

extern kernel::Framebuffer* g_Framebuffer;

namespace {
    using namespace kernel;
    using console::print;

    constexpr size_t kMaxLine = 128;

    // Splits a line into words, in place. Returns how many there are, or -1
    // if there are more than fit.
    int split(char* line, const char* (&words)[proc::kMaxArgs]) {
        int count = 0;
        for (;;) {
            while (*line == ' ')
                line++;
            if (!*line)
                return count;
            if (count == proc::kMaxArgs)
                return -1;
            words[count++] = line;
            while (*line && *line != ' ')
                line++;
            if (*line)
                *line++ = '\0';
        }
    }

    char lower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }

    bool equals_ignore_case(const char* a, const char* b) {
        while (*a && lower(*a) == lower(*b)) {
            a++;
            b++;
        }
        return lower(*a) == lower(*b);
    }

    const char* error_text(int error) {
        switch (-error) {
        case BOS_ENOENT:  return "not found";
        case BOS_EIO:     return "disk error";
        case BOS_ENOEXEC: return "not a valid program";
        case BOS_ENOMEM:  return "out of memory";
        case BOS_EISDIR:  return "is a directory";
        case BOS_EACCES:  return "is read-only";
        case BOS_EBUSY:   return "in use";
        case BOS_EEXIST:  return "already exists";
        case BOS_ENOTDIR: return "not a folder";
        case BOS_EINVAL:  return "not a valid name (8 letters, dot, 3 letters)";
        case BOS_ENOSPC:  return "disk full";
        case BOS_ENOTEMPTY: return "directory is not empty";
        default:          return "error";
        }
    }

    void cmd_help(const char*, const char*);

    void cmd_mem(const char*, const char*) {
        auto heap = mm::heap_stats();
        print("Physical: %lu KiB free of %lu KiB\n",
              mm::pmm_free_page_count() * mm::kPageSize / 1024,
              mm::pmm_total_pages() * mm::kPageSize / 1024);
        print("Heap:     %lu bytes used, %lu free, %lu blocks\n",
              heap.used_bytes, heap.free_bytes, heap.blocks);
    }

    void cmd_ticks(const char*, const char*) {
        uint64_t ms = timer::uptime_ms();
        print("%lu ticks at %u Hz, up %lu.%02lu s\n",
              timer::ticks(), timer::kHz, ms / 1000, ms % 1000 / 10);
    }

    void cmd_date(const char*, const char*) {
        bos_date d;
        if (rtc::read(&d))
            print("%04d-%02d-%02d %02d:%02d:%02d\n", d.year, d.month, d.day, d.hour, d.minute, d.second);
        else
            print("No clock found.\n");
    }

    void cmd_demo(const char*, const char*) {
        draw_demo(*g_Framebuffer);
        input::read_key();
        console::redraw();
    }

    void cmd_clear(const char*, const char*) { console::clear(); }

    void print_entry(const fs::FileInfo& f) {
        // pad the name by hand: our printf can't left-align
        print("%s", f.name);
        for (size_t i = strlen(f.name); i < 14; i++)
            console::putc(' ');
        if (f.directory)
            print("     <DIR>");
        else
            print("%10u", f.size);
        if (f.modified_date)
            print("  %04d-%02d-%02d %02d:%02d", 1980 + (f.modified_date >> 9), f.modified_date >> 5 & 15,
                  f.modified_date & 31, f.modified_time >> 11, f.modified_time >> 5 & 63);
        print("\n");
    }

    void cmd_dir(const char* path, const char*) {
        fs::FileInfo info;
        int error = fs::find(path, &info);
        if (!error && !info.directory)
            print_entry(info);
        else if (!error)
            error = fs::list(info, print_entry);
        if (error)
            print("%s: %s\n", path, error_text(error));
    }

    void cmd_type(const char* path, const char*) {
        fs::File file;
        int64_t n = fs::open(path, &file);
        char buffer[512];
        if (n == 0) {
            while ((n = fs::read(&file, buffer, sizeof(buffer))) > 0)
                for (int64_t i = 0; i < n; i++)
                    if (buffer[i] != '\r')
                        console::putc(buffer[i]);
        }
        console::fresh_line();
        if (n < 0)
            print("%s: %s\n", path, error_text((int)n));
    }

    void print_error(const char* path, int error) {
        if (error)
            print("%s: %s\n", path, error_text(error));
    }

    void cmd_copy(const char* from, const char* to) {
        if (!*from || !*to) {
            print("copy <from> <to>\n");
            return;
        }
        fs::File in, out;
        int error = fs::open(from, &in);
        if (error) {
            print_error(from, error);
            return;
        }
        fs::FileInfo old;
        if (fs::find(to, &old) == 0 && old.entry_sector == in.info.entry_sector &&
            old.entry_index == in.info.entry_index) {
            print("%s: can't copy a file to itself\n", from);
            return;
        }
        error = fs::create(to, &out);
        if (error) {
            print_error(to, error);
            return;
        }
        char buffer[512];
        int64_t n;
        while ((n = fs::read(&in, buffer, sizeof(buffer))) > 0) {
            int64_t written = fs::write(&out, buffer, n);
            if (written != n) {
                print_error(to, written < 0 ? (int)written : -BOS_ENOSPC);
                fs::remove(to);             // no half copies
                return;
            }
        }
        if (n < 0) {
            print_error(from, (int)n);
            fs::remove(to);
        }
        print_error(to, fs::flush());
    }

    void cmd_del(const char* path, const char*) {
        int error = fs::remove(path);
        print_error(path, error ? error : fs::flush());
    }

    void cmd_mkdir(const char* path, const char*) {
        int error = fs::make_directory(path);
        print_error(path, error ? error : fs::flush());
    }

    struct Command {
        const char* name;
        const char* help;
        void (*run)(const char* arg1, const char* arg2);    // "" if not given
    };

    const Command kCommands[] = {
        { "help",  "list the commands",                  cmd_help },
        { "dir",   "list files: dir [folder]",           cmd_dir },
        { "type",  "print a text file: type <file>",     cmd_type },
        { "copy",  "copy a file: copy <from> <to>",      cmd_copy },
        { "del",   "delete a file or an empty folder",   cmd_del },
        { "mkdir", "make a folder: mkdir <name>",        cmd_mkdir },
        { "mem",   "show memory use",                    cmd_mem },
        { "date",  "show the date and time",             cmd_date },
        { "ticks", "show timer ticks and uptime",        cmd_ticks },
        { "clear", "clear the screen",                   cmd_clear },
        { "demo",  "graphics test, any key to go back",  cmd_demo },
    };

    void cmd_help(const char*, const char*) {
        for (const Command& c : kCommands)
            print("%s\t%s\n", c.name, c.help);
        print("Anything else runs a program from the disk: 'hello a b' starts HELLO.ELF.\n");
    }

    void run_program(int argc, const char* const* argv) {
        // "hello" -> "hello.ELF", unless there is an extension already
        char path[kMaxLine + 4];
        size_t length = strlen(argv[0]);
        memcpy(path, argv[0], length + 1);
        bool has_dot = false;
        for (size_t i = 0; i < length; i++)
            has_dot |= path[i] == '.';
        if (!has_dot)
            memcpy(path + length, ".ELF", 5);

        int result;
        if (!proc::run(path, argc, argv, &result)) {
            if (result == -BOS_ENOENT)
                print("Unknown command or program '%s'. Try 'help' or 'dir'.\n", argv[0]);
            else
                print("%s: %s\n", path, error_text(result));
            return;
        }
        console::fresh_line();
        if (result != 0 && result != proc::kExitKilled && result != proc::kExitInterrupted)
            print("(exit code %d)\n", result);
    }

    void execute(char* line) {
        const char* words[proc::kMaxArgs];
        int count = split(line, words);
        if (count < 0)
            print("Too many arguments.\n");
        if (count <= 0)
            return;
        for (const Command& c : kCommands) {
            if (equals_ignore_case(words[0], c.name)) {
                c.run(count > 1 ? words[1] : "", count > 2 ? words[2] : "");
                return;
            }
        }
        run_program(count, words);
    }
}

namespace kernel::console {
    void run_prompt() {
        char line[kMaxLine];
        for (;;) {
            print("> ");
            if (read_line(line, sizeof(line)) < 0)
                print("^C\n");
            else
                execute(line);
        }
    }
}
