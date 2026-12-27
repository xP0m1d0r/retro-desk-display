// Start-up and the display task. This task owns the display and nobody else touches it.
// Network work happens in other tasks: net/wifi_task.cpp, net/fetch_task.cpp, net/web.cpp.
#include <Arduino.h>
#include <esp_rom_sys.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <soc/reset_reasons.h>

#include "core/logic.h"
#include "core/state.h"
#include "core/text.h"
#include "core/timezones.h"
#include "device_info.h"
#include "display/epd.h"
#include "net/fetch_task.h"
#include "net/storage.h"
#include "net/time_sync.h"
#include "net/wifi_task.h"
#include "pins.h"
#include "screens/painter.h"
#include "screens/screen.h"

namespace {

// WHY: a bit longer than the slowest real job, see AI.md "DON'T remove the watchdog or the safe mode"
constexpr uint32_t WATCHDOG_SECONDS = 90;

RTC_NOINIT_ATTR logic::CrashRecord crashRecord;  // survives a crash, not a power cut
logic::CrashGuard crashGuard(crashRecord);
char restartReason[48];

GFXcanvas1 canvas(Painter::WIDTH, Painter::HEIGHT);
Snapshot snapshot;
logic::DrawKey drawn;
uint32_t zoneVersion = UINT32_MAX;
TimeZone zone;

bool displayOff = false;
bool addressShown = false;
int64_t addressUntil = 0;

int64_t uptimeMs() { return esp_timer_get_time() / 1000; }

bool readRestartReason() {
    const char* why = "unknown";
    bool crash = false;
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: why = "power on"; break;
        case ESP_RST_SW: why = "restart"; break;
        case ESP_RST_PANIC: why = "crash"; crash = true; break;
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT: why = "crash (watchdog)"; crash = true; break;
        case ESP_RST_BROWNOUT: why = "voltage too low"; break;
        default:
            // This core has no name for a reset over USB, but the chip has one.
            if (esp_rom_get_reset_reason(0) == RESET_REASON_CORE_USB_UART) why = "USB port opened";
            break;
    }
    storage::takeRestartReason(restartReason, sizeof(restartReason));
    if (crash || restartReason[0] == 0) text::copy(restartReason, sizeof(restartReason), why);
    return crash;
}

void restartIfAsked() {
    char reason[48];
    const state::Restart request = state::restartRequest(reason, sizeof(reason));
    if (request == state::Restart::None) return;
    Serial.printf("restart: %s\n", reason);
    delay(1000);  // lets the web answer reach the browser
    if (request == state::Restart::FactoryReset) {
        storage::eraseAll();
    } else {
        storage::saveRestartReason(reason);
    }
    ESP.restart();
}

int choosePage(int64_t minute, const ScreenData& d) {
    if (snapshot.safeMode) return logic::PAGE_SAFE_MODE;
    // Once after the start, and again after joining a new network: show the address for a while.
    if (d.net.newNetwork) addressShown = false;
    if (d.net.connected && !addressShown) {
        addressShown = true;
        addressUntil = d.uptimeMs + 30 * logic::SECOND;
    }
    if (d.net.connected && d.uptimeMs < addressUntil) return logic::PAGE_ADDRESS;
    return logic::pickPage(minute, d);
}

void updateDisplay() {
    state::read(snapshot);
    if (snapshot.settingsVersion != zoneVersion) {
        clock_time::parseZone(findZoneRule(snapshot.settings.timeZone), zone);
        zoneVersion = snapshot.settingsVersion;
    }
    const int64_t uptime = uptimeMs();
    const int64_t utc = time_sync::utc();
    ScreenData d{snapshot.settings, snapshot.data, snapshot.net, utc > 0, {}, zone, uptime};
    if (d.timeKnown) d.now = clock_time::toLocal(utc, zone);

    logic::DrawKey key;
    // WHY: once a minute, see AI.md "DON'T refresh every second"
    key.minute = d.timeKnown ? utc / 60 : uptime / logic::MINUTE;
    key.page = choosePage(key.minute, d);
    key.urgent = snapshot.urgent;
    if (key == drawn) return;

    {
        Painter painter(canvas);
        drawPage(painter, key.page, d);
    }
    // WHY: this may take seconds and only this task waits, see AI.md "Four tasks and one state"
    const bool ok = epd::show(canvas.getBuffer(), uptime);
    state::changeDiagnostics([ok](Diagnostics& diag) { diag.displayWorks = ok; });
    // When the display failed we come back every minute; epd.cpp decides when to really try again.
    drawn = key;
}

}  // namespace

const char* device_info::lastRestart() { return restartReason; }
uint32_t device_info::crashes() { return crashRecord.crashes; }

void setup() {
    // WHY: never wait for a computer that is not listening, see AI.md "DON'T let log output block"
    Serial.setTxTimeoutMs(0);
    Serial.begin(115200);
    neopixelWrite(pins::RGB_LED, 0, 0, 0);  // the LED keeps its last color over a restart

    storage::begin();
    const bool crashed = readRestartReason();
    const logic::CrashGuard::Start start = crashGuard.start(crashed);
    const bool safeMode = start != logic::CrashGuard::Start::Normal;
    displayOff = start == logic::CrashGuard::Start::SafeWithoutDisplay;
    Serial.printf("Retro Desk Display %s, last restart: %s\n", device_info::VERSION, restartReason);

    Settings settings;
    storage::load(settings);
    state::setSettings(settings);
    state::setSafeMode(safeMode);

    esp_task_wdt_init(WATCHDOG_SECONDS, true);
    esp_task_wdt_add(nullptr);

    wifi::startTask();
    if (!safeMode) startFetchTask();

    // The panel hangs upside down in the case. Turning the canvas is enough.
    // WHY: see AI.md "DON'T turn the picture with panel commands"
    canvas.setRotation(2);
    if (!displayOff) epd::begin();
}

void loop() {
    esp_task_wdt_reset();
    crashGuard.tick(static_cast<uint32_t>(uptimeMs() / 1000));
    restartIfAsked();
    if (!displayOff) updateDisplay();
    delay(100);
}
