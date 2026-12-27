// A source gets data from one web API. It only builds the request and reads the answer;
// core/fetcher.cpp decides when to ask and does the rest.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "core/model.h"

struct Moment {
    int64_t uptimeMs;
    int64_t utc;  // 0 = the clock is not set yet
};

struct Source {
    const char* name;
    const char* host;  // HTTPS, port 443
    int intervalMinutes;
    bool (*wanted)(const Settings& s);  // false: do not ask at all
    bool (*buildPath)(const Settings& s, char* out, size_t size);
    // Reads the answer into `data`. Returns false, and changes nothing, when it is not usable.
    bool (*accept)(const char* json, size_t length, const Moment& now, Data& data);
    void (*forget)(Data& data);  // the settings changed: old values are for the wrong place
};

extern const Source SOURCES[];  // the list is in sources.cpp
constexpr size_t SOURCE_COUNT = 1;
