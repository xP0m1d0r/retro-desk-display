// The list of screens. To add one: write its file, declare it in screens.h, add a line here.
#include "screens/screens.h"

#include "core/logic.h"
#include "screens/painter.h"
#include "screens/screen.h"

const Screen SCREENS[] = {
    // id, title on the settings page, has something to show?, draw, shows messages?
    {"clock", "Clock", clockHasContent, drawClock, false},
    {"weather", "Weather", weatherHasContent, drawWeather, false},
    {"message", "Message", messageHasContent, drawMessage, true},
};
const size_t SCREEN_COUNT = sizeof(SCREENS) / sizeof(SCREENS[0]);
static_assert(sizeof(SCREENS) / sizeof(SCREENS[0]) <= SCREEN_COUNT_MAX, "settings keep one bit per screen");

namespace {

void drawWifiSymbol(Painter& p, const NetStatus& net) {
    GFXcanvas1& g = p.shapes();
    constexpr int LEFT = 356, BOTTOM = 40;
    if (!net.connected) {  // a cross
        for (int i = 0; i < 4; ++i) {
            g.drawLine(LEFT + 4 + i, BOTTOM - 19, LEFT + 19 + i, BOTTOM - 4, 1);
            g.drawLine(LEFT + 19 + i, BOTTOM - 19, LEFT + 4 + i, BOTTOM - 4, 1);
        }
        return;
    }
    for (int i = 0; i < 4; ++i) {
        const int height = i < net.bars ? 6 + i * 5 : 2;
        g.fillRect(LEFT + i * 6, BOTTOM - height, 4, height, 1);
    }
}

}  // namespace

void drawPage(Painter& p, int page, const ScreenData& d) {
    GFXcanvas1& g = p.shapes();
    g.fillScreen(0);
    if (page == logic::PAGE_SETUP) {
        drawSetup(p, d);
    } else if (page == logic::PAGE_ADDRESS) {
        drawAddress(p, d);
    } else if (page == logic::PAGE_SAFE_MODE) {
        drawSafeMode(p, d);
    } else if (page >= 0 && static_cast<size_t>(page) < SCREEN_COUNT) {
        SCREENS[page].draw(p, d);
        drawWifiSymbol(p, d.net);
    }
    if (d.settings.invert) {
        uint8_t* bytes = g.getBuffer();
        for (int i = 0; i < Painter::WIDTH * Painter::HEIGHT / 8; ++i) bytes[i] = static_cast<uint8_t>(~bytes[i]);
    }
}
