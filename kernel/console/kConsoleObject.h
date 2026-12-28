#pragma once
#include "core/kObject.h"

namespace kernel::console {
    // The text console as a handle: reading gives typed lines, writing prints.
    // Programs started at the prompt get it as handles 0, 1 and 2. There is
    // only one, so a line typed but not read yet goes to whoever reads next.
    Object* object();
}
