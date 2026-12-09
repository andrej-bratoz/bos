#pragma once

namespace kernel::console {
    // A tiny command prompt inside the kernel, until a real ring 3 shell exists.
    [[noreturn]] void run_prompt();
}
