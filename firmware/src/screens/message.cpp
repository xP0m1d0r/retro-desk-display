// Message: text from your network. Shows how to bring your own data to the display.
#include <stdio.h>

#include "core/model.h"
#include "screens/painter.h"
#include "screens/screens.h"

bool messageHasContent(const ScreenData& d) { return d.data.message.text[0] != 0; }

void drawMessage(Painter& p, const ScreenData& d) {
    char line[32] = "";
    if (d.timeKnown) {
        clock_time::formatTime(line, sizeof(line), d.now, d.settings.hour24);
        const int x = Painter::MARGIN + p.text(Painter::MARGIN, 42, Font::Title, line) + 8;
        if (!d.settings.hour24) p.text(x, 42, Font::Body, clock_time::amPm(d.now));
    }
    p.shapes().fillRect(Painter::MARGIN, 56, Painter::WIDTH - 2 * Painter::MARGIN, 2, 1);

    const Message& m = d.data.message;
    if (!m.text[0]) {
        p.text(Painter::MARGIN, 160, Font::Big, "No message");
        p.text(Painter::MARGIN, 200, Font::Body, "Send one from the settings");
        return;
    }
    // The biggest font that fits.
    constexpr int TOP = 64, BOTTOM = 288, WIDTH = Painter::WIDTH - 2 * Painter::MARGIN;
    const Font fonts[] = {Font::Big, Font::Title, Font::Body, Font::Small};
    for (const Font font : fonts) {
        const int height = p.paragraph(0, 0, font, m.text, WIDTH, false) * p.lineHeight(font);
        if (height > BOTTOM - TOP && font != Font::Small) continue;
        const int space = BOTTOM - TOP - height;
        const int firstBaseline = TOP + (space > 0 ? space / 2 : 0) + p.lineHeight(font) * 3 / 4;
        p.paragraph(Painter::MARGIN, firstBaseline, font, m.text, WIDTH, true,
                    (BOTTOM - TOP) / p.lineHeight(font));
        return;
    }
}
