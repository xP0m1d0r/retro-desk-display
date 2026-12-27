// Pretend flash memory with switches for the faults that the tests need.
#pragma once
#include <stddef.h>
#include <string.h>

#include <map>
#include <string>

struct FakeFlash {
    std::map<std::string, std::string> entries;
    bool damaged = false;     // begin() fails until the flash is erased
    bool writesFail = false;
    bool writesLie = false;   // reports success but stores nothing
    int writes = 0;
};
extern FakeFlash fakeFlash;

class Preferences {
public:
    bool begin(const char*) { return !fakeFlash.damaged; }
    void end() {}
    bool isKey(const char* key) { return fakeFlash.entries.count(key) > 0; }
    size_t getBytesLength(const char* key) { return isKey(key) ? fakeFlash.entries[key].size() : 0; }
    size_t getBytes(const char* key, void* out, size_t size) {
        const size_t length = getBytesLength(key);
        if (length > size) return 0;
        memcpy(out, fakeFlash.entries[key].data(), length);
        return length;
    }
    size_t putBytes(const char* key, const void* data, size_t size) {
        ++fakeFlash.writes;
        if (fakeFlash.writesFail) return 0;
        if (!fakeFlash.writesLie) fakeFlash.entries[key].assign(static_cast<const char*>(data), size);
        return size;
    }
    void remove(const char* key) { fakeFlash.entries.erase(key); }
};
