// The simulator: draws one page with the same code as the device.
// Input: JSON on stdin (tools/sim.py writes it). Output: a 400x300 PBM picture on stdout.
#include <ArduinoJson.h>

#include <iostream>
#include <iterator>
#include <string>

#include "core/logic.h"
#include "core/message.h"
#include "core/text.h"
#include "core/timezones.h"
#include "screens/painter.h"
#include "screens/screen.h"
#include "sources/weather.h"

namespace {

int fail(const std::string& why) {
    std::cerr << why << "\n";
    return 1;
}

int findPage(const std::string& name) {
    if (name == "setup") return logic::PAGE_SETUP;
    if (name == "address") return logic::PAGE_ADDRESS;
    if (name == "safe-mode") return logic::PAGE_SAFE_MODE;
    for (size_t i = 0; i < SCREEN_COUNT; ++i) {
        if (name == SCREENS[i].id) return static_cast<int>(i);
    }
    return -1;
}

// `sim settings`: checks a settings change like the device does.
int changeSettings(JsonDocument& in) {
    Settings s;
    char error[96];
    if (!settings::apply(in["current"].as<JsonObjectConst>(), s, error, sizeof(error))) return fail(error);
    if (!settings::apply(in["change"].as<JsonObjectConst>(), s, error, sizeof(error))) return fail(error);
    JsonDocument out;
    settings::toJson(s, out["stored"].to<JsonObject>(), settings::Secrets::Include);
    settings::toJson(s, out["page"].to<JsonObject>(), settings::Secrets::Hide);
    serializeJson(out, std::cout);
    return 0;
}

int listTimezones() {
    JsonDocument out;
    for (size_t i = 0; i < TIMEZONE_COUNT; ++i) out.add(TIMEZONES[i].name);
    serializeJson(out, std::cout);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "draw";
    if (mode == "timezones") return listTimezones();

    const std::string input((std::istreambuf_iterator<char>(std::cin)), {});
    JsonDocument in;
    if (deserializeJson(in, input)) return fail("input is not JSON");
    if (mode == "settings") return changeSettings(in);

    static Settings s;
    static Data data;
    static NetStatus net;
    char error[96];
    if (!settings::apply(in["settings"].as<JsonObjectConst>(), s, error, sizeof(error))) return fail(error);

    ScreenData d{s, data, net, in["utc"].is<int64_t>(), {}, {}, 100 * logic::HOUR};
    clock_time::parseZone(findZoneRule(s.timeZone), d.zone);
    const int64_t utc = in["utc"] | int64_t{0};
    if (d.timeKnown) d.now = clock_time::toLocal(utc, d.zone);

    // The weather goes through the real parser, as raw text.
    const std::string body = in["weather_body"] | "";
    if (!body.empty()) weather::parse(body.data(), body.size(), data.weather);
    const int64_t age = (in["weather_age_minutes"] | 0) * logic::MINUTE;
    data.weather.receivedUptimeMs = d.uptimeMs - age;
    data.weather.receivedUtc = utc - age / 1000;

    const char* problem = message::set(in["message"] | "", data.message);
    if (problem) return fail(problem);

    net.connected = in["wifi_bars"].is<int>();
    net.bars = in["wifi_bars"] | 0;
    net.setupOpen = in["setup_open"] | false;
    net.newNetwork = net.joinFailed = in["join_failed"] | false;
    text::copy(net.ip, sizeof(net.ip), "192.168.1.42");
    text::copy(net.setupName, sizeof(net.setupName), "Retro-Display-7F3A");
    text::copy(net.setupPassword, sizeof(net.setupPassword), "k7mw4xqr3n");

    const int page = findPage(in["page"] | "clock");
    if (page < 0) return fail("unknown page");
    GFXcanvas1 canvas(Painter::WIDTH, Painter::HEIGHT);
    Painter painter(canvas);
    drawPage(painter, page, d);

    std::cout << "P4\n400 300\n";
    std::cout.write(reinterpret_cast<const char*>(canvas.getBuffer()), Painter::WIDTH / 8 * Painter::HEIGHT);
    return 0;
}
