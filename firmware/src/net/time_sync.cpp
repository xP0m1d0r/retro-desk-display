#include "net/time_sync.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <string.h>
#include <time.h>

#include <atomic>

#include "core/clock_time.h"
#include "core/logic.h"
#include "core/text.h"

namespace time_sync {

namespace {

std::atomic<bool> answered{false};  // set from the network stack
char host[64] = "";                 // the SNTP code keeps a pointer to this
int64_t askedAt = 0;
bool waiting = false;

void onAnswer(struct timeval*) { answered = true; }

}  // namespace

void step(int64_t nowMs, const char* server) {
    char wanted[sizeof(host)];
    if (strcmp(server, "router") == 0) {
        const IPAddress router = WiFi.gatewayIP();
        snprintf(wanted, sizeof(wanted), "%u.%u.%u.%u", router[0], router[1], router[2], router[3]);
    } else {
        text::copy(wanted, sizeof(wanted), server);
    }
    const bool changed = strcmp(wanted, host) != 0;
    if (waiting && answered) waiting = false;
    // WHY: we ask again ourselves, see AI.md "DON'T show a time before the first time sync"
    const bool retry = waiting && nowMs - askedAt >= 30 * logic::SECOND;
    if (!changed && !retry) return;

    sntp_stop();  // before `host` changes, because SNTP reads it
    strcpy(host, wanted);
    if (changed) answered = known();  // a clock that runs stays valid
    waiting = true;
    askedAt = nowMs;
    sntp_set_time_sync_notification_cb(onAnswer);
    configTime(0, 0, host);
}

bool known() { return answered && time(nullptr) >= clock_time::EARLIEST_VALID_UTC; }

int64_t utc() { return known() ? static_cast<int64_t>(time(nullptr)) : 0; }

}  // namespace time_sync
