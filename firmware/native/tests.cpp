// Tests for everything that runs without hardware. Started by tools/test_all.sh.
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "Preferences.h"
#include "check.h"
#include "core/clock_time.h"
#include "core/fetcher.h"
#include "core/logic.h"
#include "core/message.h"
#include "core/state.h"
#include "core/text.h"
#include "core/timezones.h"
#include "core/web_guard.h"
#include "display/epd.h"
#include "fake_panel.h"
#include "net/storage.h"
#include "pins.h"
#include "screens/painter.h"
#include "screens/screen.h"
#include "sources/weather.h"

int checksDone = 0, checksFailed = 0;
FakeFlash fakeFlash;
int runFetch(int port, bool haveOldData, const char* pictureFile);  // test_fetch.cpp

namespace {

using logic::HOUR;
using logic::MINUTE;
using logic::SECOND;

// millis() starts again at 0 here, after 49.7 days.
constexpr int64_t MILLIS_LIMIT = int64_t{1} << 32;

bool same(const char* a, const char* b) {
    if (strcmp(a, b) == 0) return true;
    printf("  got \"%s\", wanted \"%s\"\n", a, b);
    return false;
}

LocalTime localIn(const char* zoneName, int64_t utc) {
    TimeZone zone;
    CHECK(findZoneRule(zoneName) && clock_time::parseZone(findZoneRule(zoneName), zone));
    return clock_time::toLocal(utc, zone);
}

std::string timeIn(const char* zoneName, int64_t utc) {
    const LocalTime t = localIn(zoneName, utc);
    char out[40];
    snprintf(out, sizeof(out), "%04d-%02d-%02d %02d:%02d", t.year, t.month, t.day, t.hour, t.minute);
    return out;
}

bool applyJson(const char* json, Settings& s, std::string* why = nullptr) {
    JsonDocument doc;
    CHECK(!deserializeJson(doc, json));
    char error[96];
    const bool ok = settings::apply(doc.as<JsonObjectConst>(), s, error, sizeof(error));
    CHECK(ok == (error[0] == 0));
    if (why) *why = error;
    return ok;
}

// ---- Text -----------------------------------------------------------------------------------

void testText() {
    char out[8];
    text::copy(out, sizeof(out), "M\xC3\xBCnchen");
    CHECK(same(out, "M\xC3\xBCnche"));
    text::copy(out, 3, "a\xC3\xBC");  // the umlaut does not fit any more, and must not be cut in half
    CHECK(same(out, "a"));
    CHECK(text::isValidUtf8("Z\xC3\xBCrich \xE2\x82\xAC \xF0\x9F\x98\x80"));
    for (const char* bad : {"\xC3", "\xC0\x80", "\xED\xA0\x80", "\xF5\x80\x80\x80", "\xE2\x82", "\x80", "\xFF"}) {
        CHECK(!text::isValidUtf8(bad));
    }
    CHECK(text::countChars("\xC3\xA4\xC3\xB6x") == 3);
    char replacement[4];
    text::fallback(0x2026, replacement);
    CHECK(same(replacement, "..."));
    text::fallback(0x142, replacement);
    CHECK(same(replacement, "l"));
    text::fallback(0x6771, replacement);
    CHECK(same(replacement, "?"));
}

void testMessage() {
    Message m;
    CHECK(message::set("Hi\r\nthere\t!", m) == nullptr);
    CHECK(same(m.text, "Hi\nthere !"));
    std::string longest;
    for (int i = 0; i < 200; ++i) longest += "\xF0\x9F\x98\x80";
    CHECK(message::set(longest.c_str(), m) == nullptr && longest == m.text);
    CHECK(message::set((longest + "x").c_str(), m) != nullptr && longest == m.text);
    CHECK(message::set("\xC3", m) != nullptr);
    CHECK(message::set("1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11", m) != nullptr);
    CHECK(message::set("", m) == nullptr && m.text[0] == 0);
}

// ---- Time -----------------------------------------------------------------------------------

void testClock() {
    // 28 March 2027, 01:00 UTC: Berlin jumps from 02:00 to 03:00
    CHECK(timeIn("Europe/Berlin", 1806195599) == "2027-03-28 01:59");
    CHECK(timeIn("Europe/Berlin", 1806195600) == "2027-03-28 03:00");
    // 31 October 2027, 01:00 UTC: back from 03:00 to 02:00
    CHECK(timeIn("Europe/Berlin", 1824944399) == "2027-10-31 02:59");
    CHECK(timeIn("Europe/Berlin", 1824944400) == "2027-10-31 02:00");
    // Australia: summer time over New Year, and half an hour
    CHECK(timeIn("Australia/Sydney", 1799921340) == "2027-01-14 21:09");
    CHECK(timeIn("Australia/Sydney", 1814400000) == "2027-07-01 10:00");
    CHECK(timeIn("Australia/Adelaide", 1799921340) == "2027-01-14 20:39");
    // New Year and midnight
    CHECK(timeIn("Europe/Lisbon", 1798761599) == "2026-12-31 23:59");
    CHECK(timeIn("Europe/Lisbon", 1798761600) == "2027-01-01 00:00");
    CHECK(timeIn("Pacific/Auckland", 1798761599) == "2027-01-01 12:59");

    CHECK(clock_time::isoWeek(2027, 1, 14) == 2);
    CHECK(clock_time::isoWeek(2027, 1, 1) == 53);   // still the last week of 2026
    CHECK(clock_time::isoWeek(2024, 12, 30) == 1);  // already the first week of 2025
    CHECK(localIn("Europe/Lisbon", 1799921340).weekday == 4);

    TimeZone zone;
    for (const char* bad : {"", "X", "CET", "CET-1CEST", "CET-1CEST,M3.5.0", "CET-1CEST,M13.5.0,M10.5.0",
                            "CET-1CEST,M3.5.0,M10.5.0/3x", "<+11-11", "CET-999", "CET-1CEST,M0.5.0,M10.5.0"}) {
        CHECK(!clock_time::parseZone(bad, zone));
    }
    CHECK(TIMEZONE_COUNT > 400);
    for (size_t i = 0; i < TIMEZONE_COUNT; ++i) {
        CHECK(clock_time::parseZone(TIMEZONES[i].rule, zone));
        CHECK(strlen(TIMEZONES[i].name) < sizeof(Settings::timeZone));
    }

    LocalTime t = localIn("UTC", 1799884800);  // 00:00
    char out[40];
    clock_time::formatTime(out, sizeof(out), t, true);
    CHECK(same(out, "00:00"));
    clock_time::formatTime(out, sizeof(out), t, false);
    CHECK(same(out, "12:00") && same(clock_time::amPm(t), "AM"));
    t.hour = 13;
    clock_time::formatTime(out, sizeof(out), t, false);
    CHECK(same(out, "1:00") && same(clock_time::amPm(t), "PM"));
    clock_time::formatDate(out, sizeof(out), t, DateFormat::MonthNameDay);
    CHECK(same(out, "January 14, 2027"));
}

// Reads "zone utc" lines and prints the local time. tools/check_zones.py compares it with Python.
int printZones() {
    std::string name;
    int64_t utc;
    while (std::cin >> name >> utc) {
        const LocalTime t = localIn(name.c_str(), utc);
        printf("%04d-%02d-%02d %02d:%02d:%02d %d %d\n", t.year, t.month, t.day, t.hour, t.minute, t.second, t.weekday,
               t.week);
    }
    return checksFailed;
}

// ---- Settings ---------------------------------------------------------------------------------

void testSettings() {
    Settings s;
    std::string why;
    CHECK(applyJson(R"({"place_name":"Sydney","latitude":-33.87,"longitude":151.21,"time_zone":"Australia/Sydney",
                        "hour24":false,"fahrenheit":true,"date_format":5,"invert":true,"rotate_minutes":60,
                        "screens":["message","clock"],"time_server":"router",
                        "wifi_name":"My \"net\"","wifi_password":"secret-1234","web_password":"door"})", s));
    CHECK(s.hasPlace && !s.screenOn("weather") && s.screenOn("clock") && s.screenOn("message"));

    const Settings good = s;
    const auto unchanged = [&] { return memcmp(&good, &s, sizeof(s)) == 0; };
    for (const char* bad : {
             R"({"rotate_minutes":0})", R"({"rotate_minutes":61})", R"({"rotate_minutes":"5"})",
             R"({"rotate_minutes":2.5})", R"({"invert":1})", R"({"screens":[]})", R"({"screens":["fire"]})",
             R"({"screens":"clock"})", R"({"latitude":91,"longitude":0})", R"({"latitude":"1","longitude":0})",
             R"({"latitude":1})", R"({"longitude":181,"latitude":0})", R"({"time_zone":"Mars/Base"})",
             R"({"time_zone":5})", R"({"date_format":6})", R"({"date_format":-1})", R"({"time_server":""})",
             R"({"time_server":"a b"})", R"({"time_server":"x/../y"})", R"({"wifi_password":"short"})",
             R"({"wifi_name":"Other"})", R"({"wifi_name":"123456789012345678901234567890123","wifi_password":""})",
             R"({"place_name":"a\u0000b"})", R"({"place_name":"a\nb"})", R"({"web_password":null})",
             R"({"invert":false,"rotate_minutes":99})"}) {
        const bool refused = !applyJson(bad, s, &why);
        if (!refused) printf("  accepted: %s\n", bad);
        CHECK(refused && !why.empty() && unchanged());
    }

    // Secrets never leave through the web page.
    JsonDocument doc;
    settings::toJson(s, doc.to<JsonObject>(), settings::Secrets::Hide);
    std::string page;
    serializeJson(doc, page);
    CHECK(page.find("secret-1234") == std::string::npos && page.find("door") == std::string::npos);
    CHECK(page.find("wifi_password") == std::string::npos && doc["web_password_set"] == true);

    // To flash and back
    char json[settings::STORED_SIZE];
    size_t length = settings::serialize(s, json, sizeof(json));
    Settings back;
    CHECK(length > 0 && settings::deserialize(json, length, back));
    char again[settings::STORED_SIZE];
    CHECK(settings::serialize(back, again, sizeof(again)) == length && memcmp(json, again, length) == 0);
    CHECK(!settings::deserialize(json, length / 2, back));
    CHECK(!settings::deserialize("[]", 2, back));

    // The longest possible values still fit.
    Settings big = s;
    memset(big.placeName, '"', sizeof(big.placeName) - 1);
    memset(big.wifiName, '\\', sizeof(big.wifiName) - 1);
    memset(big.wifiPassword, '"', sizeof(big.wifiPassword) - 1);
    memset(big.webPassword, '"', sizeof(big.webPassword) - 1);
    memset(big.timeServer, 'a', sizeof(big.timeServer) - 1);
    CHECK(settings::serialize(big, json, sizeof(json)) > 0);

    // A newer firmware lost a screen and a zone: keep the rest, above all the WiFi.
    const char* old = R"({"screens":["gone","message"],"time_zone":"Gone/Zone","wifi_name":"Home","wifi_password":""})";
    CHECK(settings::deserialize(old, strlen(old), back));
    CHECK(same(back.wifiName, "Home") && same(back.timeZone, "UTC") && back.screenOn("message") && !back.screenOn("clock"));
}

void testStorage() {
    fakeFlash = FakeFlash();
    storage::begin();
    Settings s;
    CHECK(!storage::load(s) && s.wifiName[0] == 0);

    const auto change = [](const char* json) {
        JsonDocument doc;
        deserializeJson(doc, json);
        char error[96];
        return storage::change(doc.as<JsonObjectConst>(), error, sizeof(error));
    };
    const auto running = [] {
        Snapshot now;
        state::read(now);
        return now.settings;
    };
    state::setSettings(s);
    CHECK(change(R"({"wifi_name":"Home","wifi_password":"12345678"})"));
    CHECK(fakeFlash.writes == 1 && same(running().wifiName, "Home"));
    CHECK(change(R"({"wifi_name":"Home"})") && fakeFlash.writes == 1);  // nothing new, no write

    // A failed write must leave the running copy as it is.
    fakeFlash.writesFail = true;
    CHECK(!change(R"({"invert":true})") && !running().invert);
    fakeFlash.writesFail = false;
    fakeFlash.writesLie = true;
    CHECK(!change(R"({"invert":true})") && !running().invert);
    fakeFlash.writesLie = false;
    CHECK(change(R"({"invert":true})") && running().invert);
    CHECK(storage::load(s) && s.invert && same(s.wifiPassword, "12345678"));

    fakeFlash.entries["settings"].resize(40);  // damaged text
    CHECK(!storage::load(s) && s.wifiName[0] == 0 && !s.invert);
    fakeFlash.damaged = true;                  // damaged flash area
    storage::begin();
    CHECK(!fakeFlash.damaged && !storage::load(s));

    char reason[48];
    storage::saveRestartReason("because");
    storage::takeRestartReason(reason, sizeof(reason));
    CHECK(same(reason, "because"));
    storage::takeRestartReason(reason, sizeof(reason));
    CHECK(reason[0] == 0);
}

// ---- Logic --------------------------------------------------------------------------------------

void testFetchTimer(int64_t start) {
    using logic::FetchResult;
    logic::FetchTimer timer;
    CHECK(timer.due(start));
    timer.finished(start, FetchResult::Ok, 30 * MINUTE, 0);
    CHECK(!timer.due(start + 30 * MINUTE - 1) && timer.due(start + 30 * MINUTE));
    timer.finished(start, FetchResult::Ok, 30 * MINUTE, UINT32_MAX);  // the random part is at most 5 minutes
    CHECK(timer.due(start + 35 * MINUTE));

    int64_t now = start, before = 0;
    for (int i = 0; i < 40; ++i) {
        timer.finished(now, FetchResult::Timeout, 30 * MINUTE, 0);
        int64_t wait = 0;
        while (!timer.due(now + wait)) wait += SECOND;
        CHECK(wait >= before && wait >= MINUTE && wait <= 30 * MINUTE);
        before = wait;
        now += wait;
    }
    CHECK(before == 30 * MINUTE);
    timer.finished(now, FetchResult::Ok, 30 * MINUTE, 0);
    CHECK(timer.failures() == 0);
    timer.finished(now, FetchResult::RateLimited, 30 * MINUTE, 0);
    CHECK(!timer.due(now + 29 * MINUTE));

    CHECK(logic::freshness(start, start + 89 * MINUTE) == logic::Freshness::Fresh);
    CHECK(logic::freshness(start, start + 90 * MINUTE) == logic::Freshness::Old);
    CHECK(logic::freshness(start, start + 6 * HOUR) == logic::Freshness::TooOld);
    // 50 days later a 32 bit time would call this fresh again.
    CHECK(logic::freshness(start, start + MILLIS_LIMIT + MINUTE) == logic::Freshness::TooOld);
}

void testWifiPlan(int64_t start) {
    using Action = logic::WifiPlan::Action;
    {   // first start, no name saved
        logic::WifiPlan plan;
        CHECK(plan.step(start, false, false, 0) == Action::OpenSetup);
        CHECK(plan.step(start + HOUR, false, false, 0) == Action::None);
        plan.nameChanged();  // the user saved a name, a phone is still in the setup network
        CHECK(plan.step(start + HOUR, true, false, 1) == Action::Join);
        CHECK(plan.setupOpen() && plan.newNetwork());
        CHECK(plan.step(start + HOUR + 60 * SECOND, true, false, 1) == Action::None);  // do not disturb
        CHECK(plan.step(start + HOUR + 120 * SECOND, true, false, 1) == Action::Join && plan.joinFailed());
        CHECK(plan.step(start + HOUR + 125 * SECOND, true, true, 1) == Action::CloseSetup);
        CHECK(!plan.setupOpen() && !plan.newNetwork() && !plan.joinFailed());
    }
    {   // the router is off for two days
        logic::WifiPlan plan;
        plan.step(start, true, true, 0);
        int joins = 0;
        int64_t opened = -1, lastJoin = start;
        for (int64_t t = start; t < start + 48 * HOUR; t += SECOND) {
            const Action action = plan.step(t, true, false, 0);
            if (action == Action::OpenSetup) opened = t - start;
            if (action == Action::Join) {
                ++joins;
                CHECK(t - lastJoin <= 31 * SECOND);
                lastJoin = t;
            }
        }
        CHECK(opened == 10 * MINUTE);
        CHECK(joins > 48 * 100);  // it never gives up
        CHECK(plan.step(start + 48 * HOUR, true, true, 0) == Action::CloseSetup);
    }
}

void testSignal(int64_t start) {
    logic::SignalBars bars;
    bars.add(start, -57);
    CHECK(bars.bars() == 4);  // the first value shows at once
    int changes = 0, before = 4;
    for (int i = 1; i < 3600; ++i) {  // an hour around the limit: one minute a bit better, the next a bit worse
        bars.add(start + i * SECOND, (i / 60 % 2 ? -56 : -60) + (i % 2 ? 4 : -4));
        if (bars.bars() != before) ++changes;
        before = bars.bars();
    }
    CHECK(changes == 0);
    bars.add(start + 3600 * SECOND, -100);  // one bad value is not enough
    CHECK(bars.bars() == 4);
    for (int i = 3601; i < 3800; ++i) bars.add(start + i * SECOND, -90);
    CHECK(bars.bars() == 0);

    logic::RoamCheck roam;
    CHECK(!roam.shouldScan(start, -90));  // not connected
    roam.connected(start);
    CHECK(!roam.shouldScan(start + 19 * SECOND, -88));
    CHECK(roam.shouldScan(start + 20 * SECOND, -88));
    CHECK(!roam.shouldScan(start + 21 * SECOND, -88));
    roam.connected(start + 30 * SECOND);
    CHECK(!roam.shouldScan(start + 60 * SECOND, -88));  // no ping-pong
    roam.connected(start + HOUR);
    CHECK(roam.shouldScan(start + HOUR + 20 * SECOND, -88));
    roam.connected(start + 3 * HOUR);
    CHECK(!roam.shouldScan(start + 3 * HOUR + 20 * SECOND, -57));  // good enough
    CHECK(logic::RoamCheck::worthMoving(-88, -57) && !logic::RoamCheck::worthMoving(-88, -85));
}

void testCrashGuard() {
    using Start = logic::CrashGuard::Start;
    logic::CrashRecord memory;
    memset(&memory, 0xA5, sizeof(memory));  // noise after a power cut
    const auto boot = [&](bool crash, uint32_t runsForSeconds) {
        logic::CrashGuard guard(memory);
        const Start result = guard.start(crash);
        guard.tick(runsForSeconds);
        return result;
    };
    CHECK(boot(false, 50) == Start::Normal);
    CHECK(boot(true, 50) == Start::Normal);
    CHECK(boot(true, 50) == Start::Normal);
    CHECK(boot(true, 10) == Start::Safe);
    CHECK(boot(true, 10) == Start::SafeWithoutDisplay);
    CHECK(boot(true, 10) == Start::SafeWithoutDisplay);
    CHECK(boot(false, 10) == Start::Normal);  // a restart from the web page leaves safe mode
    // Rare crashes over months are not a loop.
    for (int i = 0; i < 20; ++i) CHECK(boot(true, 200) == Start::Normal);
}

void testHeapAndButton(int64_t start) {
    logic::HeapWatch heap;
    CHECK(!heap.restartNeeded(start, 19000));
    CHECK(!heap.restartNeeded(start + 9 * MINUTE, 19000));
    CHECK(!heap.restartNeeded(start + 10 * MINUTE, 50000));  // recovered, count from the start again
    CHECK(!heap.restartNeeded(start + 11 * MINUTE, 19000));
    CHECK(heap.restartNeeded(start + 21 * MINUTE, 19000));

    logic::HoldButton button;
    CHECK(!button.heldFor(start, true, 10 * SECOND) && !button.heldFor(start + HOUR, true, 10 * SECOND));  // stuck
    CHECK(!button.heldFor(start + HOUR, false, 10 * SECOND));
    CHECK(!button.heldFor(start + HOUR + 1, true, 10 * SECOND));
    CHECK(!button.heldFor(start + HOUR + 9 * SECOND, true, 10 * SECOND));
    CHECK(button.heldFor(start + HOUR + 11 * SECOND, true, 10 * SECOND));
    CHECK(!button.heldFor(start + HOUR + 12 * SECOND, true, 10 * SECOND));  // only once
}

struct Scene {
    Settings settings;
    Data data;
    NetStatus net;
    ScreenData d{settings, data, net, true, {}, {}, 100 * HOUR};
    Scene() {
        strcpy(settings.wifiName, "Home");
        strcpy(settings.placeName, "Lisbon");
        settings.hasPlace = true;
        net.connected = true;
        net.bars = 4;
        clock_time::parseZone("WET0WEST,M3.5.0/1,M10.5.0", d.zone);
        d.now = clock_time::toLocal(1799921340, d.zone);
        data.weather.valid = true;
        data.weather.temperature = 14;
        data.weather.high = 16;
        data.weather.low = 9;
        data.weather.rainPercent = 20;
        data.weather.code = 2;
        data.weather.receivedUptimeMs = d.uptimeMs;
        data.weather.receivedUtc = 1799921340;
    }
};

void testPages() {
    Scene s;
    s.settings.screens = 0b111;  // only the first three, so this test stays right when you add screens
    s.settings.rotateMinutes = 5;
    CHECK(logic::pickPage(0, s.d) == 0 && logic::pickPage(4, s.d) == 0);
    CHECK(logic::pickPage(5, s.d) == 1 && logic::pickPage(10, s.d) == 0);  // no message, so its screen is skipped
    message::set("Hi", s.data.message);
    s.data.message.receivedUptimeMs = s.d.uptimeMs - HOUR;
    CHECK(logic::pickPage(10, s.d) == 2);
    s.data.message.receivedUptimeMs = s.d.uptimeMs - MINUTE;  // a new one comes first
    CHECK(logic::pickPage(0, s.d) == 2);
    s.settings.screens = 1u << 0;
    CHECK(logic::pickPage(0, s.d) == 0);  // but not if its screen is off
    s.settings.screens = 1u << 1;
    s.settings.hasPlace = false;
    CHECK(logic::pickPage(0, s.d) == 1);  // the only screen is empty: it says what is missing

    s.net.connected = false;
    s.net.setupOpen = true;
    CHECK(logic::pickPage(2, s.d) == 1 && logic::pickPage(3, s.d) == logic::PAGE_SETUP);
    s.net.newNetwork = true;
    CHECK(logic::pickPage(2, s.d) == logic::PAGE_SETUP);
    s.net.newNetwork = false;
    s.settings.wifiName[0] = 0;
    CHECK(logic::pickPage(2, s.d) == logic::PAGE_SETUP);
}

// ---- State ----------------------------------------------------------------------------------------

void testState() {
    Snapshot before, after;
    NetStatus net;
    net.connected = true;
    net.bars = 1;
    state::setNet(net);
    state::read(before);
    for (int i = 0; i < 100; ++i) {
        net.bars = static_cast<uint8_t>(i % 5);
        state::setNet(net);
    }
    state::read(after);
    CHECK(after.urgent == before.urgent && after.net.bars == 4);  // bars alone never cause a refresh
    net.connected = false;
    state::setNet(net);
    state::read(after);
    CHECK(after.urgent == before.urgent + 1);

    char reason[48];
    CHECK(state::restartRequest(reason, sizeof(reason)) == state::Restart::None);
    state::requestRestart(state::Restart::FactoryReset, "button");
    state::requestRestart(state::Restart::Plain, "web");
    CHECK(state::restartRequest(reason, sizeof(reason)) == state::Restart::FactoryReset && same(reason, "button"));
}

// Several writers and readers at once. Runs under ThreadSanitizer as well.
int testThreads() {
    std::vector<std::thread> threads;
    for (int writer = 0; writer < 2; ++writer) {
        threads.emplace_back([writer] {
            for (int i = 0; i < 3000; ++i) {
                const char letter = static_cast<char>('a' + (i + writer) % 26);
                state::changeData([&](Data& data) { memset(data.message.text, letter, 100); }, true);
                Settings s;
                memset(s.placeName, letter, 60);
                state::setSettings(s);
                state::changeDiagnostics([&](Diagnostics& d) { d.wifiDbm = -i; });
            }
        });
    }
    std::vector<int> torn(2, 0);
    for (int reader = 0; reader < 2; ++reader) {
        threads.emplace_back([reader, &torn] {
            static thread_local Snapshot copy;
            for (int i = 0; i < 3000; ++i) {
                state::read(copy);
                for (int k = 1; k < 100; ++k) torn[reader] += copy.data.message.text[k] != copy.data.message.text[0];
                for (int k = 1; k < 60; ++k) torn[reader] += copy.settings.placeName[k] != copy.settings.placeName[0];
                state::diagnostics();
            }
        });
    }
    for (std::thread& t : threads) t.join();
    CHECK(torn[0] == 0 && torn[1] == 0);
    return checksFailed;
}

// ---- Web ----------------------------------------------------------------------------------------------

void testWebGuard() {
    using namespace web_guard;
    for (const char* good : {"retro-display.local", "Retro-Display.LOCAL:80", "192.168.1.42", "10.0.0.7:80",
                             "retro-display", "retro-display-2.local", "display.lan", "x.home.arpa"}) {
        CHECK(hostAllowed(good));
    }
    for (const char* bad : {"", "evil.com", "retro-display.evil.com", "retro-display.local.evil.com", "local.", ".local",
                            "192.168.1.42.evil.com", "a b", "retro-display.local:80@evil.com", "evil.com:80", "[::1]",
                            "retro-display.fritz.box"}) {
        if (hostAllowed(bad)) printf("  accepted host %s\n", bad);
        CHECK(!hostAllowed(bad));
    }
    CHECK(!hostAllowed(std::string(300, 'a').c_str()));

    const char* host = "retro-display.local";
    const char* json = "application/json; charset=utf-8";
    CHECK(writeProblem(host, nullptr, "application/json") == nullptr);  // curl
    CHECK(writeProblem(host, "http://retro-display.local", json) == nullptr);
    CHECK(writeProblem(host, "http://evil.com", json) != nullptr);
    CHECK(writeProblem(host, "https://retro-display.local", json) != nullptr);
    CHECK(writeProblem(host, "http://retro-display.local.evil.com", json) != nullptr);
    CHECK(writeProblem(host, "null", json) != nullptr);
    CHECK(writeProblem(host, "", json) != nullptr);
    CHECK(writeProblem(host, nullptr, "text/plain") != nullptr);
    CHECK(writeProblem(host, nullptr, "application/x-www-form-urlencoded") != nullptr);
    CHECK(writeProblem(host, nullptr, nullptr) != nullptr);

    CHECK(passwordOk(nullptr, ""));
    CHECK(!passwordOk(nullptr, "door"));
    CHECK(passwordOk("Basic YWRtaW46ZG9vcg==", "door"));    // admin:door
    CHECK(passwordOk("Basic Ong6eQ==", "x:y"));             // :x:y
    CHECK(!passwordOk("Basic YWRtaW46ZG9v", "door"));       // admin:doo
    CHECK(!passwordOk("Basic YWRtaW46ZG9vcnM=", "door"));   // admin:doors
    CHECK(!passwordOk("Basic YWRtaW46", "door"));           // admin:
    CHECK(!passwordOk("Basic ZG9vcg==", "door"));           // no colon
    CHECK(!passwordOk("Basic !!!!", "door"));
    CHECK(!passwordOk("Bearer door", "door"));
    CHECK(!passwordOk((std::string("Basic ") + std::string(500, 'A')).c_str(), "door"));

    unsigned char random[10];
    for (int i = 0; i < 10; ++i) random[i] = static_cast<unsigned char>(i * 29);
    char password[11];
    makePassword(password, sizeof(password), random);
    CHECK(strlen(password) == 10 && strpbrk(password, "0O1lI") == nullptr);
}

// ---- Weather ----------------------------------------------------------------------------------------------

std::string readFile(const char* name) {
    std::ifstream file(name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

void testWeather(const char* fixture) {
    const std::string real = readFile(fixture);
    Weather w;
    CHECK(!real.empty() && weather::parse(real.data(), real.size(), w));
    CHECK(w.valid && !isnan(w.temperature) && !isnan(w.high) && !isnan(w.low) && w.code >= 0);

    // Every cut-off version is refused, and nothing changes.
    const float before = w.temperature;
    for (size_t length = 0; length + 1 < real.size(); ++length) {
        const std::string part = real.substr(0, length);  // a copy, so the sanitizer sees reads behind the end
        std::vector<char> exact(part.begin(), part.end());
        const bool accepted = weather::parse(exact.data(), exact.size(), w);
        if (accepted && real.find_first_not_of(" \r\n}", length) != std::string::npos) CHECK(!"cut-off JSON was accepted");
    }
    CHECK(w.temperature == before);

    for (const char* bad : {"{}", "[]", "null", "", "<html>", R"({"current":{}})", R"({"current":{"temperature_2m":null}})",
                            R"({"current":{"temperature_2m":"12"}})", R"({"current":{"temperature_2m":4000}})",
                            R"({"error":true,"reason":"x"})", "[[[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]]]"}) {
        CHECK(!weather::parse(bad, strlen(bad), w));
    }
    const char* little = R"({"current":{"temperature_2m":-25.4},"daily":{"temperature_2m_max":[],"temperature_2m_min":7,
                             "precipitation_probability_max":[null]}})";
    CHECK(weather::parse(little, strlen(little), w));
    CHECK(isnan(w.high) && isnan(w.low) && w.rainPercent == -1 && isnan(w.rainMm) && w.code == -1);

    // 20,000 broken answers: no crash, no memory error.
    uint32_t seed = 1;
    const auto next = [&seed] { return seed = seed * 1103515245 + 12345, seed >> 16; };
    for (int i = 0; i < 20000; ++i) {
        std::string broken = real;
        for (int k = 0; k < 4; ++k) broken[next() % broken.size()] = static_cast<char>(next());
        weather::parse(broken.data(), broken.size(), w);
    }
    for (int code = -5; code < 120; ++code) weather::description(code);

    Settings s;
    CHECK(!weather::wanted(s));  // no place, no request
    CHECK(applyJson(R"({"latitude":-33.8688,"longitude":151.2093})", s));
    CHECK(weather::wanted(s));
    char path[384];
    CHECK(weather::buildPath(s, path, sizeof(path)) && strstr(path, "latitude=-33.87&longitude=151.21&"));
    CHECK(!weather::buildPath(s, path, 50));
    CHECK(applyJson(R"({"screens":["clock"]})", s) && !weather::wanted(s));  // switched off
}

// Answers with fixed text, and can do something while the request is on its way.
class ScriptedConnection : public Connection {
public:
    std::string reply;
    std::function<void()> meanwhile = [] {};
    int opened = 0;
    int64_t time = 0;
    bool open(const char* host, int64_t) override {
        if (strcmp(host, "api.open-meteo.com") != 0) return false;  // other sources do not count here
        ++opened;
        position_ = 0;
        meanwhile();
        return true;
    }
    bool send(const char*, size_t) override { return true; }
    int receive(char* data, size_t size) override {
        const size_t count = std::min({size, reply.size() - position_, size_t{7}});  // small bites
        memcpy(data, reply.data() + position_, count);
        position_ += count;
        return count ? static_cast<int>(count) : -1;
    }
    void close() override {}
    int64_t nowMs() override { return time; }
    void pause() override { time += 10; }

private:
    size_t position_ = 0;
};

void testFetcher() {
    static Fetcher fetcher;
    static Snapshot now;
    ScriptedConnection c;
    c.reply = "HTTP/1.1 200 OK\r\n\r\n{\"current\":{\"temperature_2m\":21}}";
    const auto step = [&](int64_t time) {
        c.time = time;
        for (size_t i = 0; i < SOURCE_COUNT; ++i) fetcher.step(c, {time, 1799921340}, 0);
        state::read(now);
    };
    Settings s;
    state::setSettings(s);
    step(0);
    CHECK(c.opened == 0);  // no place yet: not a single request

    s.hasPlace = true;
    state::setSettings(s);
    step(SECOND);
    CHECK(c.opened == 1 && now.data.weather.valid && now.data.weather.temperature == 21);
    step(29 * MINUTE);
    CHECK(c.opened == 1);
    step(31 * MINUTE);
    CHECK(c.opened == 2);

    s.latitude = 50;  // another place: the old values are gone at once and the new ones come right away
    state::setSettings(s);
    c.reply = "HTTP/1.1 500 Oops\r\n\r\n";
    step(32 * MINUTE);
    CHECK(c.opened == 3 && !now.data.weather.valid);

    // The place changes while the answer for the old one is on its way. That answer must not count.
    c.reply = "HTTP/1.1 200 OK\r\n\r\n{\"current\":{\"temperature_2m\":-9}}";
    c.meanwhile = [&] {
        s.latitude = 60;
        state::setSettings(s);
    };
    c.time = 40 * MINUTE;
    fetcher.step(c, {c.time, 1799921340}, 0);  // a single request
    state::read(now);
    CHECK(c.opened == 4 && !now.data.weather.valid);
    c.meanwhile = [] {};
    step(40 * MINUTE + SECOND);
    CHECK(c.opened == 5 && now.data.weather.valid);

    s.screens = 1;  // weather switched off: no request, and the old values are gone
    state::setSettings(s);
    step(5 * HOUR);
    CHECK(c.opened == 5 && !now.data.weather.valid);
}

// ---- Drawing ---------------------------------------------------------------------------------------------------

void testPainter() {
    GFXcanvas1 canvas(Painter::WIDTH, Painter::HEIGHT);
    Painter p(canvas);
    const char* umlauts = "\xC3\x84rger mit \xC3\x9C" "berl\xC3\xA4ngen: \xC3\x96tztal, Gr\xC3\xBC\xC3\x9F" "e aus K\xC3\xB6ln und M\xC3\xBCnchen";
    for (const Font font : {Font::Small, Font::Body, Font::Title, Font::Big}) {
        CHECK(p.textWidth(font, umlauts) > 360);
        const int width = p.text(20, 100, font, umlauts, Align::Left, 360);
        CHECK(width <= 360 && width > 280);
        CHECK(p.text(20, 100, font, "", Align::Left, 360) == 0);
        // Characters that no font has still take up room, so nothing disappears silently.
        CHECK(p.textWidth(font, "\xE6\x9D\xB1") == p.textWidth(font, "?"));
        CHECK(p.textWidth(font, "\xE2\x80\xA6") == p.textWidth(font, "..."));
    }
    CHECK(p.text(0, 100, Font::Big, "W", Align::Left, 3) < 100);  // no endless loop when nothing fits
    CHECK(p.paragraph(0, 0, Font::Small, "a\n\nb", 360, false) == 3);
    CHECK(p.paragraph(0, 0, Font::Small, "a b", 360, false) == 1);
    CHECK(p.paragraph(0, 0, Font::Big, std::string(200, 'W').c_str(), 360, false) > 10);
    CHECK(p.paragraph(0, 0, Font::Big, "WWW", 1, false) == 3);  // at least one character per line
    CHECK(p.digitsWidth(Digits::Large, "00:00") <= Painter::WIDTH - 2 * 8);
    CHECK(p.digitsWidth(Digits::Large, "11:11") == p.digitsWidth(Digits::Large, "00:00"));  // no jumping
}

bool areaIsEmpty(GFXcanvas1& canvas, int x0, int y0, int x1, int y1) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (canvas.getPixel(x, y)) return false;
        }
    }
    return true;
}

// Every screen, every nasty value: borders and the WiFi corner stay free.
void testScreens() {
    GFXcanvas1 canvas(Painter::WIDTH, Painter::HEIGHT);
    Painter painter(canvas);
    Scene s;
    int pictures = 0;
    const auto check = [&](const char* what) {
        for (size_t i = 0; i < SCREEN_COUNT; ++i) {
            canvas.fillScreen(0);
            SCREENS[i].draw(painter, s.d);
            const bool clean = areaIsEmpty(canvas, 0, 0, 8, 300) && areaIsEmpty(canvas, 392, 0, 400, 300) &&
                               areaIsEmpty(canvas, 0, 0, 400, 8) && areaIsEmpty(canvas, 0, 292, 400, 300) &&
                               areaIsEmpty(canvas, Painter::CORNER_X, 0, 400, Painter::CORNER_Y);
            if (!clean) printf("  %s draws into the border or the corner: %s\n", SCREENS[i].id, what);
            CHECK(clean);
            CHECK(!areaIsEmpty(canvas, 0, 0, 400, 300));
            ++pictures;
        }
    };
    check("normal");
    for (const bool hour24 : {true, false}) {
        s.settings.hour24 = hour24;
        for (int month = 1; month <= 12; ++month) {
            for (int format = 0; format < static_cast<int>(DateFormat::Count); ++format) {
                s.settings.dateFormat = static_cast<DateFormat>(format);
                s.d.now = clock_time::toLocal((clock_time::daysFromDate(2027, month, 28) + month % 7) * 86400 + 80040, s.d.zone);
                check("dates");
            }
        }
    }
    for (const bool fahrenheit : {false, true}) {
        s.settings.fahrenheit = fahrenheit;
        for (const float t : {-25.4f, -0.4f, 0.0f, 42.0f, 60.0f, -60.0f}) {
            s.data.weather.temperature = s.data.weather.high = s.data.weather.low = t;
            for (int code = -1; code < 100; ++code) {
                s.data.weather.code = code;
                s.data.weather.isDay = code % 2;
                check("temperatures and codes");
            }
        }
    }
    s.data.weather.high = s.data.weather.low = NAN;
    s.data.weather.rainPercent = -1;
    for (const float mm : {NAN, 0.0f, 9.94f, 9.96f, 123.4f}) {
        s.data.weather.rainMm = mm;
        check("missing values");
    }
    for (const char* place : {"Llanfairpwllgwyngyllgogerychwyrndrobwllllantysiliogogogoch", "\xC5\x81\xC3\xB3""d\xC5\xBA",
                              "\xE6\x9D\xB1\xE4\xBA\xAC", "", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"}) {
        text::copy(s.settings.placeName, sizeof(s.settings.placeName), place);
        check(place);
    }
    s.data.weather.receivedUptimeMs = s.d.uptimeMs - 2 * HOUR;
    check("old weather");
    s.data.weather.receivedUptimeMs = s.d.uptimeMs - 7 * HOUR;
    check("very old weather");
    s.data.weather = Weather();
    check("no weather");
    for (const std::string& m : {std::string(200, 'W'), std::string("1\n2\n3\n4\n5\n6\n7\n8\n9\n") + std::string(150, 'W'),
                                 std::string("Ok"), std::string(200, ' '), std::string("\n\n")}) {
        CHECK(message::set(m.c_str(), s.data.message) == nullptr);
        if (m[0] == ' ' || m == "\n\n") {  // nothing to see, but it must not crash
            SCREENS[2].draw(painter, s.d);
        } else {
            check("messages");
        }
    }
    s.settings.hasPlace = false;
    s.d.timeKnown = false;
    check("nothing known");

    // The setup page with the widest name and password that can happen. The WiFi corner is not used here.
    s.net.setupOpen = true;
    for (const char letter : std::string("abcdefghijkmnpqrstuvwxyz23456789")) {
        strcpy(s.net.setupName, "Retro-Display-DDDD");
        memset(s.net.setupPassword, letter, 10);
        for (const int page : {logic::PAGE_SETUP, logic::PAGE_SAFE_MODE}) {
            drawPage(painter, page, s.d);
            CHECK(areaIsEmpty(canvas, 0, 0, 16, 300) && areaIsEmpty(canvas, 384, 0, 400, 300) &&
                  areaIsEmpty(canvas, 0, 284, 400, 300));
            // The labels must not touch the values below them.
            if (page == logic::PAGE_SETUP) {
                for (const int y : {112, 174, 236}) CHECK(areaIsEmpty(canvas, 0, y + 5, 400, y + 8));
            }
        }
    }

    // White on black is the exact opposite.
    drawPage(painter, 0, s.d);
    const std::string normal(reinterpret_cast<char*>(canvas.getBuffer()), 15000);
    s.settings.invert = true;
    drawPage(painter, 0, s.d);
    bool opposite = true;
    for (int i = 0; i < 15000; ++i) opposite = opposite && static_cast<uint8_t>(~normal[i]) == canvas.getBuffer()[i];
    CHECK(opposite);
    for (const int page : {logic::PAGE_SETUP, logic::PAGE_ADDRESS, logic::PAGE_SAFE_MODE, -1, 77}) {
        drawPage(painter, page, s.d);
    }
    printf("  %d pictures checked\n", pictures);
}

// ---- Display driver ------------------------------------------------------------------------------------------------

using Picture = std::vector<uint8_t>;

Picture picture(int seed) {
    Picture out(epd::BUFFER_SIZE);
    for (int i = 0; i < epd::BUFFER_SIZE; ++i) out[i] = static_cast<uint8_t>((i * seed) >> 3);
    return out;
}

bool glassShows(const Picture& p) {
    for (int i = 0; i < epd::BUFFER_SIZE; ++i) {
        if (fakePanel.glass[i] != static_cast<uint8_t>(~p[i])) return false;  // the panel uses 1 = white
    }
    return true;
}

void testDisplay() {
    fakePanel.reset();
    int64_t now = 0;
    epd::begin();
    CHECK(fakePanel.sck == pins::DISPLAY_CLK && fakePanel.mosi == pins::DISPLAY_DIN && fakePanel.miso == -1);

    // First picture after the start: a full refresh, because nobody knows what the glass shows.
    Picture current = picture(3);
    CHECK(epd::show(current.data(), now) && glassShows(current));
    CHECK(fakePanel.fullRefreshes >= 1 && fakePanel.partialRefreshes == 0);

    // The same picture again: nothing to do.
    const int before = fakePanel.fullRefreshes + fakePanel.partialRefreshes;
    CHECK(epd::show(current.data(), now));
    CHECK(fakePanel.fullRefreshes + fakePanel.partialRefreshes == before);

    // Two single pixels change. Every pixel in the box around them must be driven,
    // also the ones that keep their color. Outside of the box nothing may move.
    current[100 * 50 + 10] ^= 0x01;
    current[140 * 50 + 20] ^= 0x80;
    CHECK(epd::show(current.data(), now) && glassShows(current));
    CHECK(fakePanel.partialRefreshes == 1);
    bool boxDriven = true, restQuiet = true;
    for (int y = 0; y < 300; ++y) {
        for (int x = 0; x < 50; ++x) {
            const bool inside = y >= 100 && y <= 140 && x >= 10 && x <= 20;
            if (inside && fakePanel.driven[y * 50 + x] != 0xFF) boxDriven = false;
            if (!inside && fakePanel.driven[y * 50 + x] != 0x00) restQuiet = false;
        }
    }
    CHECK(boxDriven);
    CHECK(restQuiet);

    // Another area: the first box must stay quiet now.
    current[10 * 50 + 40] ^= 0xFF;
    CHECK(epd::show(current.data(), now) && glassShows(current));
    CHECK(fakePanel.driven[100 * 50 + 10] == 0 && fakePanel.driven[10 * 50 + 40] == 0xFF);

    // After 50 partial refreshes comes a full one.
    const int fullBefore = fakePanel.fullRefreshes;
    int partial = fakePanel.partialRefreshes;
    while (fakePanel.fullRefreshes == fullBefore && partial < 200) {
        current[(partial * 77) % epd::BUFFER_SIZE] ^= 0x10;
        CHECK(epd::show(current.data(), now) && glassShows(current));
        ++partial;
    }
    CHECK(fakePanel.partialRefreshes == epd::MAX_PARTIAL_REFRESHES);
    CHECK(fakePanel.fastestClock == 2000000);

    // BUSY hangs. The call ends after a limited time and the display is reported as broken.
    fakePanel.busyStuck = true;
    current[0] ^= 0xFF;
    uint64_t started = fakePanel.timeUs;
    CHECK(!epd::show(current.data(), now) && !epd::working());
    CHECK(fakePanel.timeUs - started < 45 * 1000000ull);
    CHECK(fakePanel.resets >= 2);  // it started the panel again before giving up

    // For the next 10 minutes it does not even try, so the rest of the device keeps running.
    started = fakePanel.timeUs;
    CHECK(!epd::show(current.data(), now + 9 * MINUTE) && fakePanel.timeUs == started);

    // The plug is back in: the next try works and draws everything again.
    fakePanel.busyStuck = false;
    CHECK(epd::show(current.data(), now + 11 * MINUTE) && epd::working() && glassShows(current));

    CHECK(fakePanel.misusedPins.empty());  // the library never touched a pin that is not in the list
}

}  // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "zones") return printZones();
    if (mode == "threads") return testThreads();
    if (mode == "fetch") return runFetch(atoi(argv[2]), atoi(argv[3]) != 0, argv[4]);

    const std::pair<const char*, std::function<void()>> tests[] = {
        {"text", testText},
        {"message", testMessage},
        {"clock and time zones", testClock},
        {"settings", testSettings},
        {"storage", testStorage},
        {"crash guard", testCrashGuard},
        {"pages", testPages},
        {"state", testState},
        {"web guard", testWebGuard},
        {"weather", [&] { testWeather(argv[1]); }},
        {"fetcher", testFetcher},
        {"painter", testPainter},
        {"screens", testScreens},
        {"display driver", testDisplay},
    };
    for (const auto& test : tests) {
        const int failedBefore = checksFailed;
        test.second();
        printf("%s %s\n", checksFailed == failedBefore ? "ok    " : "FAILED", test.first);
    }
    // The timing logic at the start, right before and after millis() overflows, and after two years.
    for (const int64_t start : {int64_t{0}, MILLIS_LIMIT - 5 * MINUTE, MILLIS_LIMIT, 730 * 24 * HOUR}) {
        testFetchTimer(start);
        testWifiPlan(start);
        testSignal(start);
        testHeapAndButton(start);
    }
    printf("%s timers over the 49 day limit\n", checksFailed ? "      " : "ok    ");
    printf("%d checks, %d failed\n", checksDone, checksFailed);
    return checksFailed ? 1 : 0;
}
