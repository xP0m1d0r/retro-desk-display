#include "core/message.h"

#include <string.h>

#include "core/text.h"

namespace message {

const char* set(const char* text, Message& out) {
    if (!text::isValidUtf8(text)) return "text is not valid UTF-8";
    if (text::countChars(text) > Message::MAX_CHARS) return "text is too long (limit: 200 characters)";
    int lines = 1;
    char result[sizeof(out.text)] = "";
    for (const char* p = text; const uint32_t c = text::nextChar(p);) {
        if (c == '\r') continue;
        if (c == '\n' && ++lines > MAX_LINES) return "text has too many lines (limit: 10)";
        const bool control = (c < 0x20 && c != '\n') || (c >= 0x7F && c < 0xA0);
        text::append(result, sizeof(result), control ? ' ' : c);
    }
    strcpy(out.text, result);
    return nullptr;
}

}  // namespace message
