// The list of time zones for the settings page: IANA name -> POSIX rule.
#pragma once
#include <stddef.h>

struct NamedZone {
    const char* name;
    const char* rule;
};

extern const NamedZone TIMEZONES[];
extern const size_t TIMEZONE_COUNT;

const char* findZoneRule(const char* name);  // nullptr when the name is unknown
