#include "core/timezones.h"

#include <string.h>

const NamedZone TIMEZONES[] = {
#include "core/timezones_data.h"
};

const size_t TIMEZONE_COUNT = sizeof(TIMEZONES) / sizeof(TIMEZONES[0]);

const char* findZoneRule(const char* name) {
    for (const NamedZone& zone : TIMEZONES) {
        if (strcmp(zone.name, name) == 0) return zone.rule;
    }
    return nullptr;
}
