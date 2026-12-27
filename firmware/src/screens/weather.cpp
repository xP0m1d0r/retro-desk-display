// Weather: time, sky symbol, temperature, high, low, rain. Shows how to use data from an API.
#include <math.h>
#include <stdio.h>

#include "core/logic.h"
#include "core/model.h"
#include "screens/painter.h"
#include "screens/screens.h"
#include "screens/weather_icons.h"
#include "sources/weather.h"

namespace {

int roundedDegrees(float celsius, const Settings& s) {
    return static_cast<int>(lroundf(s.fahrenheit ? celsius * 9 / 5 + 32 : celsius));
}

void formatDegrees(char* out, size_t size, float celsius, const Settings& s) {
    if (isnan(celsius)) {
        snprintf(out, size, "--");
    } else {
        snprintf(out, size, "%d\xC2\xB0", roundedDegrees(celsius, s));
    }
}

// One of the three columns at the bottom: small label, big value.
void column(Painter& p, int x, const char* label, const char* value) {
    p.text(x, 246, Font::Small, label);
    p.text(x, 279, Font::Title, value, Align::Left, 112);
}

void drawNoData(Painter& p, const char* title, const char* hint) {
    p.text(Painter::WIDTH / 2, 176, Font::Big, title, Align::Center);
    p.text(Painter::WIDTH / 2, 216, Font::Body, hint, Align::Center);
}

}  // namespace

bool weatherHasContent(const ScreenData& d) { return d.settings.hasPlace; }

void drawWeather(Painter& p, const ScreenData& d) {
    const Settings& s = d.settings;
    const Weather& w = d.data.weather;

    char line[48] = "--:--";
    if (d.timeKnown) clock_time::formatTime(line, sizeof(line), d.now, s.hour24);
    const int left = Painter::MARGIN + p.digits(Painter::MARGIN, 70, Digits::Small, line) + 12;
    int placeLeft = left;
    if (d.timeKnown && !s.hour24) placeLeft += p.text(left, 40, Font::Body, clock_time::amPm(d.now)) + 12;
    if (s.placeName[0]) {
        p.text(Painter::CORNER_X - 12, 40, Font::Body, s.placeName, Align::Right, Painter::CORNER_X - 12 - placeLeft);
    }

    if (!s.hasPlace) return drawNoData(p, "No place yet", "Choose one in the settings");
    if (!w.valid) return drawNoData(p, "No data", "Asking for the weather ...");
    const logic::Freshness age = logic::freshness(w.receivedUptimeMs, d.uptimeMs);
    if (age == logic::Freshness::TooOld) return drawNoData(p, "No data", "No answer for 6 hours");

    // Under the place: what the sky does, or from when the values are if they are old.
    snprintf(line, sizeof(line), "%s", weather::description(w.code));
    if (age == logic::Freshness::Old && w.receivedUtc > 0) {
        char time[8];
        const LocalTime t = clock_time::toLocal(w.receivedUtc, d.zone);
        clock_time::formatTime(time, sizeof(time), t, s.hour24);
        snprintf(line, sizeof(line), "from %s %s", time, s.hour24 ? "" : clock_time::amPm(t));
    }
    const int right = Painter::WIDTH - Painter::MARGIN;
    p.text(right, 72, Font::Body, line, Align::Right, right - left);

    drawSky(p, 84, 148, weather::sky(w.code), w.isDay);
    formatDegrees(line, sizeof(line), w.temperature, s);
    p.digits(168, 190, Digits::Medium, line);

    p.shapes().fillRect(Painter::MARGIN, 220, Painter::WIDTH - 2 * Painter::MARGIN, 2, 1);
    formatDegrees(line, sizeof(line), w.high, s);
    column(p, Painter::MARGIN, "High", line);
    formatDegrees(line, sizeof(line), w.low, s);
    column(p, 144, "Low", line);
    if (w.rainPercent >= 0) {
        snprintf(line, sizeof(line), "%d%%", w.rainPercent);
    } else if (!isnan(w.rainMm)) {
        snprintf(line, sizeof(line), "%.*f mm", w.rainMm < 10 ? 1 : 0, static_cast<double>(w.rainMm));
    } else {
        snprintf(line, sizeof(line), "--");
    }
    column(p, 268, "Rain", line);
}
