#include "sources/weather.h"

#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>

namespace weather {

bool wanted(const Settings& s) { return s.hasPlace && s.screenOn("weather"); }

bool buildPath(const Settings& s, char* out, size_t size) {
    // Two decimals are about one kilometer: good enough for weather, and nobody learns the address.
    const int length = snprintf(out, size,
                                "/v1/forecast?latitude=%.2f&longitude=%.2f"
                                "&current=temperature_2m,weather_code,is_day"
                                "&daily=temperature_2m_max,temperature_2m_min,"
                                "precipitation_probability_max,precipitation_sum"
                                "&timezone=auto&forecast_days=1",
                                static_cast<double>(s.latitude), static_cast<double>(s.longitude));
    return length > 0 && static_cast<size_t>(length) < size;
}

namespace {
// NAN when the value is missing, not a number, or outside the range.
float numberIn(JsonVariantConst value, float low, float high) {
    if (!value.is<float>()) return NAN;
    const float number = value.as<float>();
    return number >= low && number <= high ? number : NAN;
}
}  // namespace

bool parse(const char* json, size_t length, Weather& out) {
    JsonDocument doc;
    if (deserializeJson(doc, json, length, DeserializationOption::NestingLimit(6)) != DeserializationError::Ok) {
        return false;
    }
    JsonVariantConst current = doc["current"];
    JsonVariantConst daily = doc["daily"];

    Weather w;
    w.temperature = numberIn(current["temperature_2m"], -90, 70);
    if (isnan(w.temperature)) return false;  // without it there is nothing to show
    const float code = numberIn(current["weather_code"], 0, 99);
    w.code = isnan(code) ? -1 : static_cast<int>(code);
    w.isDay = (current["is_day"] | 1) != 0;
    w.high = numberIn(daily["temperature_2m_max"][0], -90, 70);
    w.low = numberIn(daily["temperature_2m_min"][0], -90, 70);
    const float chance = numberIn(daily["precipitation_probability_max"][0], 0, 100);
    w.rainPercent = isnan(chance) ? -1 : static_cast<int>(lroundf(chance));
    w.rainMm = numberIn(daily["precipitation_sum"][0], 0, 2000);
    w.valid = true;
    out = w;
    return true;
}

bool accept(const char* json, size_t length, const Moment& now, Data& data) {
    Weather w;
    if (!parse(json, length, w)) return false;
    w.receivedUptimeMs = now.uptimeMs;
    w.receivedUtc = now.utc;
    data.weather = w;
    return true;
}

void forget(Data& data) { data.weather = Weather(); }

Sky sky(int code) {
    if (code == 0) return Sky::Clear;
    if (code == 1 || code == 2) return Sky::PartlyCloudy;
    if (code == 3) return Sky::Cloudy;
    if (code == 45 || code == 48) return Sky::Fog;
    if (code >= 51 && code <= 57) return Sky::Drizzle;
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return Sky::Rain;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return Sky::Snow;
    if (code >= 95 && code <= 99) return Sky::Storm;
    return Sky::Unknown;
}

const char* description(int code) {
    switch (code) {
        case 1: return "Mostly clear";
        case 56: case 57: return "Icy drizzle";
        case 66: case 67: return "Icy rain";
        case 80: case 81: case 82: return "Showers";
        case 85: case 86: return "Snow showers";
        default: break;
    }
    switch (sky(code)) {
        case Sky::Clear: return "Clear sky";
        case Sky::PartlyCloudy: return "Partly cloudy";
        case Sky::Cloudy: return "Cloudy";
        case Sky::Fog: return "Fog";
        case Sky::Drizzle: return "Drizzle";
        case Sky::Rain: return "Rain";
        case Sky::Snow: return "Snow";
        case Sky::Storm: return "Storm";
        default: return "";
    }
}

}  // namespace weather
