// A small HTTPS GET that never takes too long and never takes too much memory.
// The bytes come from a Connection, so the tests can run it against a nasty fake server.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "core/logic.h"

class Connection {
public:
    virtual ~Connection() = default;
    virtual bool open(const char* host, int64_t timeoutMs) = 0;
    virtual bool send(const char* data, size_t size) = 0;
    // Bytes read, 0 = nothing there yet, -1 = the other side closed the connection.
    virtual int receive(char* data, size_t size) = 0;
    virtual void close() = 0;
    virtual int64_t nowMs() = 0;
    virtual void pause() = 0;  // sleep a few milliseconds
};

namespace http {

// Reads the whole answer into `buffer`. On Ok, `body` points into it and ends with a zero.
// An answer that does not fit is an error, never a cut-off text.
logic::FetchResult get(Connection& c, const char* host, const char* path, char* buffer, size_t size,
                       int64_t timeoutMs, const char*& body, size_t& bodyLength);

}  // namespace http
