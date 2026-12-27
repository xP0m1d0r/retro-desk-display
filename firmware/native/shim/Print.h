#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <string>

// Just enough of the Arduino Print class for the display libraries.
class Print {
public:
    virtual ~Print() = default;
    virtual size_t write(uint8_t) = 0;
    virtual size_t write(const uint8_t* data, size_t size) {
        for (size_t i = 0; i < size; ++i) write(data[i]);
        return size;
    }
    size_t print(const char* s) { return write(reinterpret_cast<const uint8_t*>(s), strlen(s)); }
};
