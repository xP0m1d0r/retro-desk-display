// HTTPS connection for core/http_get. Certificates are always checked.
#pragma once
#include <WiFiClientSecure.h>

#include "core/http_get.h"

class HttpsConnection : public Connection {
public:
    bool open(const char* host, int64_t timeoutMs) override;
    bool send(const char* data, size_t size) override;
    int receive(char* data, size_t size) override;
    void close() override;
    int64_t nowMs() override;
    void pause() override;

private:
    WiFiClientSecure client_;
};
