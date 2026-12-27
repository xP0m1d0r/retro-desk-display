#include "net/https.h"

#include <esp_timer.h>
#include <time.h>

#include "core/clock_time.h"
#include "net/time_sync.h"

extern const uint8_t caBundle[] asm("_binary_certs_x509_crt_bundle_bin_start");

namespace {

int64_t toUtc(const mbedtls_x509_time& t) {
    return clock_time::daysFromDate(t.year, t.mon, t.day) * 86400 + t.hour * 3600 + t.min * 60 + t.sec;
}

// WHY: we check the dates ourselves, see AI.md "Certificate dates are checked by hand"
bool datesAreFine(const mbedtls_x509_crt* certificate) {
    const int64_t now = time_sync::utc();
    if (now == 0) return true;  // no clock yet; signature and name were checked in any case
    if (!certificate) return false;
    return now >= toUtc(certificate->valid_from) && now <= toUtc(certificate->valid_to);
}

}  // namespace

bool HttpsConnection::open(const char* host, int64_t timeoutMs) {
    // WHY: a wide list of root certificates and no setInsecure(), see AI.md "DON'T call setInsecure()"
    client_.setCACertBundle(caBundle);
    // WHY: the library default is two minutes, see AI.md "DON'T wait without a limit"
    client_.setHandshakeTimeout(static_cast<unsigned long>(timeoutMs / 1000));
    if (!client_.connect(host, 443, static_cast<int32_t>(timeoutMs / 2))) {
        char why[100] = "";
        client_.lastError(why, sizeof(why));
        Serial.printf("https: %s: %s\n", host, why);
        return false;
    }
    if (datesAreFine(client_.getPeerCertificate())) return true;
    Serial.printf("https: %s: certificate is outside its dates\n", host);
    return false;
}

bool HttpsConnection::send(const char* data, size_t size) {
    return client_.write(reinterpret_cast<const uint8_t*>(data), size) == size;
}

int HttpsConnection::receive(char* data, size_t size) {
    const int waiting = client_.available();
    if (waiting > 0) return client_.read(reinterpret_cast<uint8_t*>(data), size);
    return waiting < 0 || !client_.connected() ? -1 : 0;
}

void HttpsConnection::close() { client_.stop(); }
int64_t HttpsConnection::nowMs() { return esp_timer_get_time() / 1000; }
void HttpsConnection::pause() { delay(10); }
