// Clock: big time, date, week number. After the first time sync it needs no internet.
#include <stdio.h>

#include "core/model.h"
#include "screens/painter.h"
#include "screens/screens.h"

bool clockHasContent(const ScreenData&) { return true; }

void drawClock(Painter& p, const ScreenData& d) {
    if (!d.timeKnown) {
        p.digits(Painter::WIDTH / 2, 206, Digits::Large, "--:--", Align::Center);
        p.text(Painter::WIDTH / 2, 272, Font::Body, "Waiting for the time", Align::Center);
        return;
    }
    char line[48];
    p.text(Painter::MARGIN, 46, Font::Title, clock_time::weekdayName(d.now.weekday));
    snprintf(line, sizeof(line), "Week %d", d.now.week);
    p.text(Painter::CORNER_X - 12, 46, Font::Body, line, Align::Right);

    clock_time::formatTime(line, sizeof(line), d.now, d.settings.hour24);
    p.digits(Painter::WIDTH / 2, 210, Digits::Large, line, Align::Center);

    int space = Painter::WIDTH - 2 * Painter::MARGIN;
    if (!d.settings.hour24) {
        space -= 12 + p.text(Painter::WIDTH - Painter::MARGIN, 274, Font::Title, clock_time::amPm(d.now), Align::Right);
    }
    clock_time::formatDate(line, sizeof(line), d.now, d.settings.dateFormat);
    p.text(Painter::MARGIN, 274, Font::Title, line, Align::Left, space);
}
