// The user-space side of common/platform.h.
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>


namespace platform {
    Buffer::Buffer() : m_buffer_size(0), m_buffer(nullptr) {}
    Buffer::Buffer(uint32_t size) : m_buffer_size(size), m_buffer(malloc(size)) {} 
    Buffer::Buffer(const Buffer& b) {
        m_buffer = malloc(b.size());
        memcpy(raw(),b.raw(), b.size());
        m_buffer_size = b.size();
    }

    Buffer::Buffer(Buffer&& b) {
        m_buffer = b.m_buffer;
        m_buffer_size = b.m_buffer_size;
        //
        b.m_buffer = nullptr;
        b.m_buffer_size = 0;
    }

    Buffer::~Buffer() {
        if(m_buffer) {
            free(m_buffer);
            m_buffer = nullptr;
        }
        m_buffer_size = 0;
    }

    bool Buffer::append(void* data, uint32_t size) {
        uint32_t cur_size = m_buffer_size;
        if(increase(size)) {
            memcpy((char*)raw() + cur_size, data, size);
            return true;
        }
        return false;
    }

    void* Buffer::raw() const { return m_buffer; }
    bool Buffer::increase(uint32_t inc) { 
        m_buffer = realloc(m_buffer, size() + inc); 
        if(m_buffer) {
            m_buffer_size = m_buffer_size + inc;
            return true;
        }
        m_buffer_size = 0;
        return false;
    }
    uint32_t Buffer::size() const { return m_buffer != nullptr ? m_buffer_size : 0; };
}