// The data that travels between the network side and the screens. Plain structs only.
#pragma once
#include <math.h>
#include <stdint.h>

#include "core/clock_time.h"
#include "core/settings.h"

struct Weather {
    bool valid = false;
    float temperature = NAN;   // all temperatures in degrees Celsius
    float high = NAN;
    float low = NAN;
    int rainPercent = -1;      // -1 = the API did not send it
    float rainMm = NAN;
    int code = -1;             // WMO weather code
    bool isDay = true;
    int64_t receivedUptimeMs = 0;
    int64_t receivedUtc = 0;   // 0 = the clock was not set yet
};

struct Message {
    static constexpr int MAX_CHARS = 200;
    char text[MAX_CHARS * 4 + 1] = "";
    int64_t receivedUptimeMs = 0;
    int64_t receivedUtc = 0;
};

// Everything the sources and the web page deliver for the screens.
struct Data {
    Weather weather;
    Message message;
};

struct NetStatus {
    bool connected = false;
    bool setupOpen = false;     // our own WiFi is open
    bool joinFailed = false;    // tried to join, did not work yet
    bool newNetwork = false;    // a new WiFi name was saved and has not worked yet
    uint8_t bars = 0;           // 0-4
    char ip[16] = "";
    char setupName[24] = "";
    char setupPassword[12] = "";
};

// What a screen gets to draw. A screen needs nothing else.
struct ScreenData {
    const Settings& settings;
    const Data& data;
    const NetStatus& net;
    bool timeKnown;
    LocalTime now;
    TimeZone zone;
    int64_t uptimeMs;
};
