#pragma once

namespace kernel::debug {
    void kSerialInit(void);
    void kSerialPutc(char c);
    void kSerialPuts(const char* s);
}
