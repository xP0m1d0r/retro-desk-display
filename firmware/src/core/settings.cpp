#include "core/settings.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "core/text.h"
#include "core/timezones.h"
#include "screens/screen.h"

bool Settings::screenOn(const char* id) const {
    for (size_t i = 0; i < SCREEN_COUNT; ++i) {
        if (strcmp(SCREENS[i].id, id) == 0) return screens & (1u << i);
    }
    return false;
}

namespace settings {

namespace {

const char* const DATE_FORMATS[] = {"14 January 2027", "January 14, 2027", "2027-01-14",
                                    "14.01.2027",      "14/01/2027",       "01/14/2027"};
static_assert(sizeof(DATE_FORMATS) / sizeof(DATE_FORMATS[0]) == static_cast<size_t>(DateFormat::Count), "");

// Reads single values and remembers the first problem.
class Reader {
public:
    Reader(JsonObjectConst in, char* error, size_t errorSize) : in_(in), error_(error), errorSize_(errorSize) {
        error_[0] = 0;
    }
    bool ok() const { return error_[0] == 0; }
    bool has(const char* key) const { return !in_[key].isUnbound(); }

    void fail(const char* format, ...) __attribute__((format(printf, 2, 3))) {
        if (!ok()) return;
        va_list args;
        va_start(args, format);
        vsnprintf(error_, errorSize_, format, args);
        va_end(args);
    }

    void flag(const char* key, bool& out) {
        if (!has(key)) return;
        if (!in_[key].is<bool>()) return fail("%s must be true or false", key);
        out = in_[key];
    }
    void number(const char* key, int low, int high, uint8_t& out) {
        if (!has(key)) return;
        const int value = in_[key] | -1;
        if (!in_[key].is<int>() || value < low || value > high) {
            return fail("%s must be a whole number from %d to %d", key, low, high);
        }
        out = static_cast<uint8_t>(value);
    }
    void text(const char* key, char* out, size_t size) {
        if (!has(key)) return;
        const JsonString value = in_[key];
        if (value.isNull()) return fail("%s must be text", key);
        // A zero byte inside the text would hide the rest from every check below.
        if (strlen(value.c_str()) != value.size()) return fail("%s contains a zero byte", key);
        if (value.size() >= size) return fail("%s is too long (limit: %u bytes)", key, unsigned(size - 1));
        if (!::text::isValidUtf8(value.c_str())) return fail("%s is not valid UTF-8", key);
        for (const char* p = value.c_str(); *p; ++p) {
            if (static_cast<uint8_t>(*p) < 0x20) return fail("%s contains a control character", key);
        }
        strcpy(out, value.c_str());
    }
    JsonVariantConst raw(const char* key) const { return in_[key]; }

private:
    JsonObjectConst in_;
    char* error_;
    size_t errorSize_;
};

bool isHostName(const char* s) {
    if (!*s || *s == '.' || *s == '-') return false;
    for (; *s; ++s) {
        if (!isalnum(static_cast<unsigned char>(*s)) && *s != '.' && *s != '-' && *s != ':') return false;
    }
    return true;
}

enum class Origin { Web, Flash };

// Flash may hold the name of a screen or zone that a newer firmware no longer has.
// That must not throw away the WiFi password with it, so such names are skipped there.
void readScreens(Reader& r, Settings& s, Origin origin) {
    if (!r.has("screens")) return;
    if (!r.raw("screens").is<JsonArrayConst>()) return r.fail("screens must be a list of names");
    uint32_t mask = 0;
    for (JsonVariantConst item : r.raw("screens").as<JsonArrayConst>()) {
        const char* id = item | "";
        size_t i = 0;
        while (i < SCREEN_COUNT && strcmp(SCREENS[i].id, id) != 0) ++i;
        if (i == SCREEN_COUNT) {
            if (origin == Origin::Flash) continue;
            return r.fail("unknown screen: %.20s", id);
        }
        mask |= 1u << i;
    }
    if (mask == 0 && origin == Origin::Flash) return;
    if (mask == 0) return r.fail("switch on at least one screen");
    s.screens = mask;
}

void readPlace(Reader& r, Settings& s) {
    r.text("place_name", s.placeName, sizeof(s.placeName));
    if (!r.has("latitude") && !r.has("longitude")) return;
    if (r.raw("latitude").isNull() && r.raw("longitude").isNull()) {  // null, null = forget the place
        s.hasPlace = false;
        s.latitude = s.longitude = 0;
        s.placeName[0] = 0;
        return;
    }
    const float lat = r.raw("latitude") | NAN;
    const float lon = r.raw("longitude") | NAN;
    if (!(lat >= -90 && lat <= 90)) return r.fail("latitude must be a number from -90 to 90");
    if (!(lon >= -180 && lon <= 180)) return r.fail("longitude must be a number from -180 to 180");
    s.latitude = lat;
    s.longitude = lon;
    s.hasPlace = true;
}

void readWifi(Reader& r, Settings& s) {
    char before[sizeof(s.wifiName)];
    strcpy(before, s.wifiName);
    r.text("wifi_name", s.wifiName, sizeof(s.wifiName));
    r.text("wifi_password", s.wifiPassword, sizeof(s.wifiPassword));
    if (strcmp(before, s.wifiName) != 0 && !r.has("wifi_password")) {
        r.fail("wifi_password is missing (use \"\" for an open network)");
    }
    const size_t length = strlen(s.wifiPassword);
    if (length > 0 && length < 8) r.fail("wifi_password needs at least 8 characters");
}

bool applyFrom(Origin origin, JsonObjectConst in, Settings& target, char* error, size_t errorSize) {
    Settings s = target;
    Reader r(in, error, errorSize);

    readScreens(r, s, origin);
    r.number("rotate_minutes", 1, 60, s.rotateMinutes);
    r.flag("invert", s.invert);
    readPlace(r, s);
    r.flag("fahrenheit", s.fahrenheit);
    r.flag("hour24", s.hour24);

    uint8_t format = static_cast<uint8_t>(s.dateFormat);
    r.number("date_format", 0, static_cast<int>(DateFormat::Count) - 1, format);
    s.dateFormat = static_cast<DateFormat>(format);

    r.text("time_zone", s.timeZone, sizeof(s.timeZone));
    if (!findZoneRule(s.timeZone)) {
        if (origin == Origin::Web) r.fail("time_zone is not in the list");
        strcpy(s.timeZone, "UTC");
    }
    r.text("time_server", s.timeServer, sizeof(s.timeServer));
    if (!isHostName(s.timeServer)) r.fail("time_server must be a host name, an IP address or the word router");

    readWifi(r, s);
    r.text("web_password", s.webPassword, sizeof(s.webPassword));

    if (!r.ok()) return false;
    target = s;
    return true;
}

}  // namespace

bool apply(JsonObjectConst in, Settings& target, char* error, size_t errorSize) {
    return applyFrom(Origin::Web, in, target, error, errorSize);
}

void toJson(const Settings& s, JsonObject out, Secrets secrets) {
    JsonArray screens = out["screens"].to<JsonArray>();
    for (size_t i = 0; i < SCREEN_COUNT; ++i) {
        if (s.screens & (1u << i)) screens.add(SCREENS[i].id);
    }
    out["rotate_minutes"] = s.rotateMinutes;
    out["invert"] = s.invert;
    out["place_name"] = s.placeName;
    if (s.hasPlace) {
        out["latitude"] = s.latitude;
        out["longitude"] = s.longitude;
    } else {
        out["latitude"] = nullptr;
        out["longitude"] = nullptr;
    }
    out["fahrenheit"] = s.fahrenheit;
    out["hour24"] = s.hour24;
    out["date_format"] = static_cast<uint8_t>(s.dateFormat);
    out["time_zone"] = s.timeZone;
    out["time_server"] = s.timeServer;
    out["wifi_name"] = s.wifiName;

    if (secrets == Secrets::Include) {
        out["wifi_password"] = s.wifiPassword;
        out["web_password"] = s.webPassword;
        return;
    }
    out["web_password_set"] = s.webPassword[0] != 0;
    // Lists for the web page, so a new screen or date format shows up there by itself.
    JsonArray available = out["available_screens"].to<JsonArray>();
    for (size_t i = 0; i < SCREEN_COUNT; ++i) {
        JsonObject item = available.add<JsonObject>();
        item["id"] = SCREENS[i].id;
        item["title"] = SCREENS[i].title;
    }
    JsonArray formats = out["date_formats"].to<JsonArray>();
    for (const char* example : DATE_FORMATS) formats.add(example);
}

size_t serialize(const Settings& s, char* out, size_t size) {
    JsonDocument doc;
    toJson(s, doc.to<JsonObject>(), Secrets::Include);
    if (doc.overflowed() || measureJson(doc) >= size) return 0;
    return serializeJson(doc, out, size);
}

bool deserialize(const char* json, size_t length, Settings& out) {
    JsonDocument doc;
    if (deserializeJson(doc, json, length) != DeserializationError::Ok) return false;
    if (!doc.is<JsonObject>()) return false;
    Settings s;
    char error[96];
    if (!applyFrom(Origin::Flash, doc.as<JsonObjectConst>(), s, error, sizeof(error))) return false;
    out = s;
    return true;
}

}  // namespace settings
