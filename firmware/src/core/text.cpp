#include "core/text.h"

#include <string.h>

namespace text {

uint32_t nextChar(const char*& p) {
    const uint8_t first = static_cast<uint8_t>(*p);
    if (first == 0) return 0;
    ++p;
    if (first < 0x80) return first;

    int more;
    uint32_t value;
    uint32_t smallest;
    if ((first & 0xE0) == 0xC0) {
        more = 1; value = first & 0x1F; smallest = 0x80;
    } else if ((first & 0xF0) == 0xE0) {
        more = 2; value = first & 0x0F; smallest = 0x800;
    } else if ((first & 0xF8) == 0xF0) {
        more = 3; value = first & 0x07; smallest = 0x10000;
    } else {
        return 0xFFFD;
    }
    for (; more > 0; --more) {
        const uint8_t next = static_cast<uint8_t>(*p);
        if ((next & 0xC0) != 0x80) return 0xFFFD;  // also stops at the end of the text
        value = (value << 6) | (next & 0x3F);
        ++p;
    }
    const bool surrogate = value >= 0xD800 && value <= 0xDFFF;
    if (value < smallest || value > 0x10FFFF || surrogate) return 0xFFFD;
    return value;
}

bool append(char* out, size_t size, uint32_t c) {
    char bytes[4];
    size_t count;
    if (c < 0x80) {
        bytes[0] = static_cast<char>(c);
        count = 1;
    } else if (c < 0x800) {
        bytes[0] = static_cast<char>(0xC0 | (c >> 6));
        bytes[1] = static_cast<char>(0x80 | (c & 0x3F));
        count = 2;
    } else if (c < 0x10000) {
        bytes[0] = static_cast<char>(0xE0 | (c >> 12));
        bytes[1] = static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        bytes[2] = static_cast<char>(0x80 | (c & 0x3F));
        count = 3;
    } else {
        bytes[0] = static_cast<char>(0xF0 | (c >> 18));
        bytes[1] = static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        bytes[2] = static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        bytes[3] = static_cast<char>(0x80 | (c & 0x3F));
        count = 4;
    }
    const size_t used = strlen(out);
    if (used + count + 1 > size) return false;
    memcpy(out + used, bytes, count);
    out[used + count] = 0;
    return true;
}

bool isValidUtf8(const char* s) {
    while (*s) {
        const char* before = s;
        const uint32_t c = nextChar(s);
        // U+FFFD itself is legal when it was really sent as three bytes.
        if (c == 0xFFFD && strncmp(before, "\xEF\xBF\xBD", 3) != 0) return false;
    }
    return true;
}

size_t countChars(const char* s) {
    size_t count = 0;
    while (nextChar(s)) ++count;
    return count;
}

void copy(char* out, size_t size, const char* in) {
    if (size == 0) return;
    size_t length = strlen(in);
    if (length >= size) {
        length = size - 1;
        while (length > 0 && (static_cast<uint8_t>(in[length]) & 0xC0) == 0x80) --length;
    }
    memmove(out, in, length);
    out[length] = 0;
}

void fallback(uint32_t c, char out[4]) {
    struct Pair { uint32_t from; char to[4]; };
    static const Pair pairs[] = {
        {0x2026, "..."}, {0x2013, "-"}, {0x2014, "-"}, {0x2212, "-"}, {0x2010, "-"}, {0x2011, "-"},
        {0x2018, "'"}, {0x2019, "'"}, {0x201A, ","}, {0x201C, "\""}, {0x201D, "\""}, {0x201E, "\""},
        {0x2022, "\xC2\xB7"}, {0x20AC, "EUR"}, {0x00A0, " "}, {0x202F, " "}, {0x2009, " "}, {0x2192, "->"},
        // Romanian comma letters and capital sharp s
        {0x0218, "S"}, {0x0219, "s"}, {0x021A, "T"}, {0x021B, "t"}, {0x1E9E, "SS"},
    };
    for (const Pair& pair : pairs) {
        if (pair.from == c) {
            strcpy(out, pair.to);
            return;
        }
    }
    // Zero-width characters and variation selectors: draw nothing.
    out[0] = 0;
    if (c == 0x200B || c == 0x200C || c == 0x200D || c == 0xFEFF || (c >= 0xFE00 && c <= 0xFE0F)) return;
    // Latin Extended-A as plain letters, for fonts that stop at U+00FF.
    static const char latin[] =
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTt"
        "UuUuUuUuUuUuWwYyYZzZzZzs";
    const bool isLatin = c >= 0x100 && c < 0x100 + sizeof(latin) - 1;
    out[0] = isLatin ? latin[c - 0x100] : '?';
    out[1] = 0;
}

}  // namespace text
