#include "net/fetch_task.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>

#include "core/fetcher.h"
#include "net/https.h"
#include "net/time_sync.h"

namespace {

void run(void*) {
    static Fetcher fetcher;
    esp_task_wdt_add(nullptr);
    while (true) {
        esp_task_wdt_reset();
        if (WiFi.isConnected()) {
            // WHY: one connection at a time, see AI.md "DON'T open two HTTPS connections at once"
            HttpsConnection connection;
            fetcher.step(connection, {connection.nowMs(), time_sync::utc()}, esp_random());
        }
        delay(1000);
    }
}

}  // namespace

void startFetchTask() { xTaskCreate(run, "fetch", 10 * 1024, nullptr, 1, nullptr); }
