// All settings: defaults, limits, checks, and the way to and from JSON.
// The web page, the flash memory and the tests all go through these functions.
#pragma once
#include <ArduinoJson.h>
#include <stdint.h>

#include "core/clock_time.h"

struct Settings {
    uint32_t screens = 0xFFFFFFFF;  // one bit per entry in SCREENS, see screens/screen.h
    uint8_t rotateMinutes = 5;
    bool invert = false;

    char placeName[65] = "";
    bool hasPlace = false;
    float latitude = 0;
    float longitude = 0;
    bool fahrenheit = false;

    bool hour24 = true;
    DateFormat dateFormat = DateFormat::DayMonthName;
    char timeZone[40] = "UTC";
    char timeServer[64] = "pool.ntp.org";  // the word "router" means: ask my router

    char wifiName[33] = "";
    char wifiPassword[65] = "";
    char webPassword[65] = "";

    bool screenOn(const char* id) const;
};

namespace settings {

// Changes only the keys that are in `in`. Everything is checked first: when one value is
// wrong, `target` stays as it was and `error` says why (plain English, for the web page).
bool apply(JsonObjectConst in, Settings& target, char* error, size_t errorSize);

enum class Secrets { Hide, Include };

// WHY: secrets are hidden unless asked for, see AI.md "DON'T send or log passwords"
void toJson(const Settings& s, JsonObject out, Secrets secrets);

// The text that is stored in flash. Returns 0 when it does not fit.
size_t serialize(const Settings& s, char* out, size_t size);
// Unknown keys are ignored, missing keys keep their default. False: the text is damaged.
bool deserialize(const char* json, size_t length, Settings& out);

constexpr size_t STORED_SIZE = 1536;

}  // namespace settings
