#include "fakes.h"
#include "proc/kMutex.h"
#include "test.h"

// Tests run on one thread, so a mutex only needs to count. Unlocking one that
// isn't locked is a bug in the code under test.
namespace {
    int g_held;
}

int test::held_mutexes() { return g_held; }

namespace kernel {
    void Mutex::lock() {
        if (m_depth++ == 0)
            g_held++;
    }

    void Mutex::unlock() {
        if (m_depth == 0) {
            test::fail(__FILE__, __LINE__, "Mutex::unlock() of a mutex that isn't locked");
            return;
        }
        if (--m_depth == 0)
            g_held--;
    }
}
