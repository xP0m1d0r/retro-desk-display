#include "net/wifi_task.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <esp_wifi.h>

#include <atomic>
#include <mutex>

#include "core/logic.h"
#include "core/state.h"
#include "core/text.h"
#include "core/web_guard.h"
#include "net/time_sync.h"
#include "net/web.h"
#include "pins.h"

namespace wifi {

namespace {

std::atomic<bool> scanFinished{false};
std::atomic<bool> scanWanted{false};
std::atomic<bool> scanRunning{false};

std::mutex listMutex;
Network list[MAX_NETWORKS];
size_t listCount = 0;

// Everything below belongs to the network task alone.
logic::WifiPlan plan;
logic::SignalBars signalBars;
logic::RoamCheck roam;
logic::HeapWatch heapWatch;
logic::HoldButton bootButton;
Snapshot now_;
NetStatus net;
DNSServer dns;
int64_t scanStarted = 0;
bool scanIsForRoaming = false;
bool wasConnected = false;
bool leaving = false;  // told the radio to disconnect, but it has not happened yet
bool mdnsRunning = false;
int64_t lastSecond = -1;

int64_t uptimeMs() { return esp_timer_get_time() / 1000; }

void join() {
    // WHY: not the fast defaults, see AI.md "DON'T connect to the first access point"
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    WiFi.disconnect();
    const Settings& s = now_.settings;
    Serial.printf("wifi: joining \"%s\"\n", s.wifiName);  // never print the password
    WiFi.begin(s.wifiName, s.wifiPassword[0] ? s.wifiPassword : nullptr);
}

void openSetup() {
    WiFi.mode(WIFI_AP_STA);
    // The random numbers are only truly random while the radio runs, so this comes after mode().
    uint8_t random[10];
    esp_fill_random(random, sizeof(random));
    char password[sizeof(random) + 1];
    web_guard::makePassword(password, sizeof(password), random);
    uint8_t mac[6];
    WiFi.macAddress(mac);
    snprintf(net.setupName, sizeof(net.setupName), "Retro-Display-%02X%02X", mac[4], mac[5]);
    text::copy(net.setupPassword, sizeof(net.setupPassword), password);
    const bool ok = WiFi.softAP(net.setupName, net.setupPassword);
    dns.start(53, "*", WiFi.softAPIP());
    Serial.printf("wifi: setup network %s %s\n", net.setupName, ok ? "is open" : "did not start");
}

void closeSetup() {
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    net.setupName[0] = net.setupPassword[0] = 0;
    Serial.println("wifi: setup network closed");
}

// ---- Scanning -----------------------------------------------------------------------------

void startScan(int64_t now, bool forRoaming) {
    scanFinished = false;
    scanRunning = true;
    scanIsForRoaming = forRoaming;
    scanStarted = now;
    WiFi.scanDelete();
    if (WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) scanRunning = false;
}

void rememberNetworks(int count) {
    std::lock_guard<std::mutex> lock(listMutex);
    listCount = 0;
    // The driver sorts by signal, so the first entry of a name is the strongest one.
    for (int i = 0; i < count && listCount < MAX_NETWORKS; ++i) {
        const auto* found = static_cast<const wifi_ap_record_t*>(WiFi.getScanInfoByIndex(i));
        if (!found) continue;
        const char* name = reinterpret_cast<const char*>(found->ssid);
        bool known = name[0] == 0 || !text::isValidUtf8(name);
        for (size_t k = 0; k < listCount; ++k) known = known || strcmp(list[k].name, name) == 0;
        if (known) continue;
        text::copy(list[listCount].name, sizeof(list[listCount].name), name);
        list[listCount].dbm = found->rssi;
        list[listCount].open = found->authmode == WIFI_AUTH_OPEN;
        ++listCount;
    }
}

void moveIfBetter(int count) {
    int best = -127;
    for (int i = 0; i < count; ++i) {
        const auto* found = static_cast<const wifi_ap_record_t*>(WiFi.getScanInfoByIndex(i));
        if (found && strcmp(reinterpret_cast<const char*>(found->ssid), now_.settings.wifiName) == 0) {
            best = max(best, static_cast<int>(found->rssi));
        }
    }
    const int current = WiFi.RSSI();
    Serial.printf("wifi: signal %d dBm, best access point %d dBm\n", current, best);
    if (logic::RoamCheck::worthMoving(current, best)) WiFi.disconnect();  // the plan joins again right away
}

void checkScan(int64_t now) {
    if (!scanRunning) {
        // Not while joining: the radio cannot do both.
        const bool idle = net.connected || !now_.settings.wifiName[0] || plan.joinFailed();
        if (scanWanted && idle) {
            scanWanted = false;
            startScan(now, false);
        }
        return;
    }
    // WHY: wait for the event, see AI.md "DON'T poll scanComplete()"
    if (!scanFinished && now - scanStarted < 15 * logic::SECOND) return;
    if (scanFinished) {
        const int count = max(0, static_cast<int>(WiFi.scanComplete()));
        rememberNetworks(count);
        if (scanIsForRoaming && net.connected) moveIfBetter(count);
    } else {
        Serial.println("wifi: scan gave no answer");
        esp_wifi_scan_stop();
    }
    WiFi.scanDelete();
    scanRunning = false;
}

// ---- The loop -----------------------------------------------------------------------------

void followPlan(int64_t now) {
    using Action = logic::WifiPlan::Action;
    if (scanRunning) return;
    const int guests = plan.setupOpen() ? WiFi.softAPgetStationNum() : 0;
    switch (plan.step(now, now_.settings.wifiName[0] != 0, net.connected, guests)) {
        case Action::Join: join(); break;
        case Action::OpenSetup:
            openSetup();
            scanWanted = true;  // so the setup page can offer a list
            break;
        case Action::CloseSetup: closeSetup(); break;
        case Action::None: break;
    }
}

void onConnected(int64_t now) {
    signalBars.reset();
    roam.connected(now);
    const IPAddress ip = WiFi.localIP();
    snprintf(net.ip, sizeof(net.ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    Serial.printf("wifi: connected, http://%s/, %d dBm\n", net.ip, WiFi.RSSI());
    if (!mdnsRunning && MDNS.begin(HOST_NAME)) {
        MDNS.addService("http", "tcp", 80);
        mdnsRunning = true;
    }
}

void everySecond(int64_t now) {
    if (net.connected) {
        const int dbm = WiFi.RSSI();
        signalBars.add(now, dbm);
        net.bars = signalBars.bars();
        state::changeDiagnostics([&](Diagnostics& d) { d.wifiDbm = dbm; });
        if (!scanRunning && roam.shouldScan(now, dbm)) startScan(now, true);
        time_sync::step(now, now_.settings.timeServer);
    }
    // WHY: measure first, restart later, see AI.md "DON'T restart on a schedule"
    if (heapWatch.restartNeeded(now, heap_caps_get_largest_free_block(MALLOC_CAP_8BIT))) {
        state::requestRestart(state::Restart::Plain, "memory was too fragmented");
    }
}

void run(void*) {
    esp_task_wdt_add(nullptr);
    WiFi.onEvent([](arduino_event_id_t) { scanFinished = true; }, ARDUINO_EVENT_WIFI_SCAN_DONE);
    // Our own storage and our own plan. Two bosses for one radio would fight.
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.setHostname(HOST_NAME);
    WiFi.mode(WIFI_STA);
    startWebServer();

    state::read(now_);
    uint32_t settingsVersion = now_.settingsVersion;
    char name[sizeof(Settings::wifiName)], password[sizeof(Settings::wifiPassword)];
    strcpy(name, now_.settings.wifiName);
    strcpy(password, now_.settings.wifiPassword);

    while (true) {
        esp_task_wdt_reset();
        const int64_t now = uptimeMs();
        state::read(now_);
        if (now_.settingsVersion != settingsVersion) {
            settingsVersion = now_.settingsVersion;
            if (strcmp(name, now_.settings.wifiName) != 0 || strcmp(password, now_.settings.wifiPassword) != 0) {
                strcpy(name, now_.settings.wifiName);
                strcpy(password, now_.settings.wifiPassword);
                plan.nameChanged();
                leaving = WiFi.isConnected();
                WiFi.disconnect();
            }
        }

        if (!WiFi.isConnected()) leaving = false;
        net.connected = !leaving && WiFi.isConnected() && WiFi.localIP() != IPAddress(0, 0, 0, 0);
        if (net.connected && !wasConnected) onConnected(now);
        if (!net.connected && wasConnected) Serial.println("wifi: connection lost");
        if (!net.connected) net.ip[0] = 0;
        wasConnected = net.connected;

        checkScan(now);
        followPlan(now);
        if (plan.setupOpen()) dns.processNextRequest();
        if (now / 1000 != lastSecond) {
            lastSecond = now / 1000;
            everySecond(now);
        }
        net.setupOpen = plan.setupOpen();
        net.joinFailed = plan.joinFailed();
        net.newNetwork = plan.newNetwork();
        state::setNet(net);

        if (bootButton.heldFor(now, digitalRead(pins::BOOT_BUTTON) == LOW, 10 * logic::SECOND)) {
            state::requestRestart(state::Restart::FactoryReset, "BOOT button");
        }
        delay(plan.setupOpen() ? 10 : 50);
    }
}

}  // namespace

void startTask() {
    pinMode(pins::BOOT_BUTTON, INPUT_PULLUP);
    xTaskCreate(run, "wifi", 8 * 1024, nullptr, 1, nullptr);
}

void requestScan() { scanWanted = true; }

size_t networks(Network (&out)[MAX_NETWORKS], bool& scanning) {
    std::lock_guard<std::mutex> lock(listMutex);
    scanning = scanRunning || scanWanted;
    memcpy(out, list, sizeof(list));
    return listCount;
}

}  // namespace wifi
