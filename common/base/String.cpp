#include "base/String.h"
#include "base/cstring.h"

namespace kstd {
    string::string(const char* ch) {
        m_size = strlen(ch);
        m_memory = new char[m_size + 1];
        memset(m_memory,0,m_size +1);
        memcpy(m_memory, ch, m_size);
    }

    string::string(char ch) {
        m_size = sizeof(char);
        m_memory = new char[m_size + 1];
        memset(m_memory, 0, m_size +1);
        memcpy(m_memory, &ch, m_size);
    }

    string::string(const string& othr) {
        m_size = othr.m_size;
        m_memory = new char[othr.m_size + 1];
        memset(m_memory,0,m_size +1);
        memcpy(m_memory, othr.m_memory, m_size);
    }

    string::string(string&& othr) : m_size(othr.m_size), m_memory(othr.m_memory) {
        othr.m_size = 0;
        othr.m_memory = nullptr;
    }

    string& string::operator=(string othr) {
        // Swap buffers; othr's destructor frees our old one.
        int size = m_size;
        char* memory = m_memory;
        m_size = othr.m_size;
        m_memory = othr.m_memory;
        othr.m_size = size;
        othr.m_memory = memory;
        return *this;
    }

    string::~string() {
        if(m_memory) delete [] m_memory;
        m_size = 0;
    }

    string string::operator+(const string& s) {
        string orig(c_str());
        orig.append(s);
        return orig;
    }

    void string::operator+=(const string& s) {
        append(s);
    }

    int string::length() const { return m_size; }
    char string::at(uint32_t index) const {
        return m_memory[index]; 
    }

    void string::append(const string& other) {
        char* new_memory = new char[m_size + other.m_size + 1];
        memset(new_memory, 0, m_size + other.m_size + 1);
        memcpy(new_memory, m_memory, m_size);
        memcpy(new_memory + m_size, other.m_memory, other.m_size);
        delete [] m_memory;
        m_memory = new_memory;
        m_size = m_size + other.m_size;
    }

    bool string::equals(const kstd::string& other) const {
        if(other.length() != length()) return false;
        for(int i = 0; i < length(); i++) {
            if(other.at(i) != at(i)) return false;
        }
        return true;
    }

    char string::operator[](uint32_t value) {
        return m_memory[value];
    }

    bool string::operator==(const string& other) {
        return equals(other);        
    }

    bool string::operator!=(const string& other) {
        return !equals(other);        
    }

    const char* string::c_str() const { return m_memory ? m_memory : ""; }
}
