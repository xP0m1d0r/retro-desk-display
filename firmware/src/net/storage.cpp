#include "net/storage.h"

#include <Arduino.h>
#include <Preferences.h>
#include <nvs_flash.h>
#include <stdio.h>
#include <string.h>

#include "core/state.h"

namespace storage {

namespace {

Preferences preferences;
constexpr const char* AREA = "display";
constexpr const char* KEY_SETTINGS = "settings";
constexpr const char* KEY_REASON = "restart";

size_t readText(const char* key, char* out, size_t size) {
    const size_t length = preferences.isKey(key) ? preferences.getBytesLength(key) : 0;
    if (length == 0 || length >= size || preferences.getBytes(key, out, length) != length) {
        out[0] = 0;
        return 0;
    }
    out[length] = 0;
    return length;
}

}  // namespace

void begin() {
    if (preferences.begin(AREA)) return;
    Serial.println("storage: flash area damaged, back to factory settings");
    eraseAll();
    preferences.begin(AREA);
}

bool load(Settings& out) {
    char json[settings::STORED_SIZE];
    const size_t length = readText(KEY_SETTINGS, json, sizeof(json));
    out = Settings();
    if (length == 0) return false;
    if (settings::deserialize(json, length, out)) return true;
    Serial.println("storage: settings damaged, back to factory settings");
    return false;
}

bool save(const Settings& s) {
    char wanted[settings::STORED_SIZE];
    const size_t length = settings::serialize(s, wanted, sizeof(wanted));
    if (length == 0) return false;
    char stored[settings::STORED_SIZE];
    if (readText(KEY_SETTINGS, stored, sizeof(stored)) == length && memcmp(stored, wanted, length) == 0) return true;
    if (preferences.putBytes(KEY_SETTINGS, wanted, length) != length) return false;
    return readText(KEY_SETTINGS, stored, sizeof(stored)) == length && memcmp(stored, wanted, length) == 0;
}

bool change(JsonObjectConst in, char* error, size_t errorSize) {
    Snapshot now;
    state::read(now);
    if (!settings::apply(in, now.settings, error, errorSize)) return false;
    // WHY: flash first, then the running copy, see AI.md "DON'T change settings before they are saved"
    if (!save(now.settings)) {
        snprintf(error, errorSize, "could not write to the flash memory, nothing changed");
        return false;
    }
    state::setSettings(now.settings);
    return true;
}

void eraseAll() {
    preferences.end();
    nvs_flash_deinit();
    nvs_flash_erase();
    nvs_flash_init();
}

void saveRestartReason(const char* reason) { preferences.putBytes(KEY_REASON, reason, strlen(reason)); }

void takeRestartReason(char* out, size_t size) {
    if (readText(KEY_REASON, out, size) > 0) preferences.remove(KEY_REASON);
}

}  // namespace storage
