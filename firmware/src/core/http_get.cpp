#include "core/http_get.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace http {

using logic::FetchResult;

namespace {

// Finds "Name: value" in the headers. Returns the start of the value or nullptr.
const char* findHeader(const char* headers, const char* name) {
    const size_t length = strlen(name);
    for (const char* line = strstr(headers, "\r\n"); line; line = strstr(line + 2, "\r\n")) {
        if (strncasecmp(line + 2, name, length) != 0 || line[2 + length] != ':') continue;
        const char* value = line + 2 + length + 1;
        while (*value == ' ') ++value;
        return value;
    }
    return nullptr;
}

FetchResult readAnswer(Connection& c, char* buffer, size_t size, int64_t deadline, size_t& used) {
    used = 0;
    while (true) {
        if (c.nowMs() >= deadline) return FetchResult::Timeout;
        if (used + 1 >= size) return FetchResult::TooBig;
        const int count = c.receive(buffer + used, size - 1 - used);
        if (count < 0) break;  // HTTP/1.0: the end of the connection is the end of the answer
        if (count == 0) {
            c.pause();
            continue;
        }
        used += static_cast<size_t>(count);
    }
    buffer[used] = 0;
    return FetchResult::Ok;
}

FetchResult checkAnswer(char* buffer, size_t used, const char*& body, size_t& bodyLength) {
    if (used == 0) return FetchResult::NoConnection;
    if (strlen(buffer) != used) return FetchResult::BadData;  // a zero byte does not belong in JSON
    int status = 0;
    if (sscanf(buffer, "HTTP/%*d.%*d %3d", &status) != 1) return FetchResult::BadData;
    if (status == 429) return FetchResult::RateLimited;
    if (status != 200) return FetchResult::HttpError;

    char* end = strstr(buffer, "\r\n\r\n");
    if (!end) return FetchResult::BadData;
    end[2] = 0;  // now the headers are a text of their own
    body = end + 4;
    bodyLength = used - static_cast<size_t>(body - buffer);

    if (findHeader(buffer, "Transfer-Encoding")) return FetchResult::BadData;  // not allowed in HTTP/1.0
    if (const char* length = findHeader(buffer, "Content-Length")) {
        if (!isdigit(static_cast<unsigned char>(*length))) return FetchResult::BadData;
        if (strtoul(length, nullptr, 10) != bodyLength) return FetchResult::BadData;  // cut off on the way
    }
    return bodyLength > 0 ? FetchResult::Ok : FetchResult::BadData;
}

}  // namespace

FetchResult get(Connection& c, const char* host, const char* path, char* buffer, size_t size, int64_t timeoutMs,
                const char*& body, size_t& bodyLength) {
    const int64_t deadline = c.nowMs() + timeoutMs;
    // WHY: HTTP/1.0, see AI.md "Our own small HTTP request instead of HTTPClient"
    const int length = snprintf(buffer, size,
                                "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: retro-desk-display\r\n"
                                "Accept: application/json\r\nConnection: close\r\n\r\n",
                                path, host);
    if (length <= 0 || static_cast<size_t>(length) >= size) return FetchResult::TooBig;

    if (!c.open(host, timeoutMs)) {
        c.close();
        return FetchResult::NoConnection;
    }
    size_t used = 0;
    FetchResult result = c.send(buffer, static_cast<size_t>(length)) ? readAnswer(c, buffer, size, deadline, used)
                                                                     : FetchResult::NoConnection;
    c.close();
    return result == FetchResult::Ok ? checkAnswer(buffer, used, body, bodyLength) : result;
}

}  // namespace http
