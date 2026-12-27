#include "core/web_guard.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <initializer_list>

namespace web_guard {

bool hostAllowed(const char* host) {
    char name[64];
    const size_t length = strcspn(host, ":");
    if (length == 0 || length >= sizeof(name)) return false;
    memcpy(name, host, length);
    name[length] = 0;
    for (const char* p = host + length; *p; ++p) {  // only digits may follow the ':'
        if (p != host + length && !isdigit(static_cast<unsigned char>(*p))) return false;
    }

    bool onlyDigitsAndDots = true;
    for (const char* p = name; *p; ++p) {
        if (!isalnum(static_cast<unsigned char>(*p)) && *p != '.' && *p != '-') return false;
        if (!isdigit(static_cast<unsigned char>(*p)) && *p != '.') onlyDigitsAndDots = false;
    }
    if (onlyDigitsAndDots) return true;  // no DNS involved, so nothing to fake
    if (!strchr(name, '.')) return true;
    for (const char* ending : {".local", ".lan", ".home.arpa", ".internal"}) {
        const size_t endingLength = strlen(ending);
        if (length > endingLength && strcasecmp(name + length - endingLength, ending) == 0) return true;
    }
    return false;
}

const char* writeProblem(const char* host, const char* origin, const char* contentType) {
    // Browsers always send the origin with a POST. curl and Home Assistant do not send it.
    if (origin) {
        if (strncasecmp(origin, "http://", 7) != 0 || strcasecmp(origin + 7, host) != 0) {
            return "request comes from another web site";
        }
    }
    // A foreign web page cannot send this type without asking first, and we never say yes.
    constexpr const char* JSON = "application/json";
    if (!contentType || strncasecmp(contentType, JSON, strlen(JSON)) != 0) {
        return "send JSON with the header Content-Type: application/json";
    }
    return nullptr;
}

namespace {

int base64Value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    return c == '/' ? 63 : -1;
}

}  // namespace

bool passwordOk(const char* header, const char* password) {
    if (password[0] == 0) return true;
    if (!header || strncasecmp(header, "Basic ", 6) != 0) return false;

    char decoded[160];
    size_t length = 0;
    uint32_t bits = 0;
    int count = 0;
    for (const char* p = header + 6; *p && *p != '='; ++p) {
        const int value = base64Value(*p);
        if (value < 0 || length + 1 >= sizeof(decoded)) return false;
        bits = (bits << 6 | static_cast<uint32_t>(value)) & 0xFFFFFF;
        count += 6;
        if (count >= 8) {
            count -= 8;
            decoded[length++] = static_cast<char>(bits >> count & 0xFF);
        }
    }
    decoded[length] = 0;

    const char* colon = strchr(decoded, ':');
    if (!colon) return false;
    const char* given = colon + 1;
    // Compare every byte, so the time it takes does not tell how much was right.
    const size_t givenLength = strlen(given), wantedLength = strlen(password);
    unsigned difference = givenLength != wantedLength;
    for (size_t i = 0; i < givenLength; ++i) {
        difference |= static_cast<unsigned char>(given[i]) ^ static_cast<unsigned char>(password[i % wantedLength]);
    }
    return difference == 0;
}

void makePassword(char* out, size_t size, const unsigned char* random) {
    static const char letters[] = "abcdefghijkmnpqrstuvwxyz23456789";  // 32 signs: every one is equally likely
    static_assert(sizeof(letters) - 1 == 32, "");
    for (size_t i = 0; i + 1 < size; ++i) out[i] = letters[random[i] % 32];
    out[size - 1] = 0;
}

}  // namespace web_guard
