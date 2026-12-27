#include "display/epd.h"

#include <Arduino.h>
#include <SPI.h>
#include <gdey/GxEPD2_420_GDEY042T81.h>
#include <string.h>

#include "pins.h"

namespace epd {

namespace {

// WHY: this class and no other, see AI.md "DON'T switch the display driver class"
GxEPD2_420_GDEY042T81 panel(pins::DISPLAY_CS, pins::DISPLAY_DC, pins::DISPLAY_RST, pins::DISPLAY_BUSY);

uint8_t shown[BUFFER_SIZE];   // what the glass shows right now
bool shownIsKnown = false;    // false: nobody knows, so only a full refresh is safe
int partialCount = 0;
bool failed = false;
int64_t failedAt = 0;

struct Area { int x, y, w, h; };

void startPanel() {
    panel.init(115200, true, 2, false);
    shownIsKnown = false;
}

// WHY: only after a refresh, see AI.md "DON'T check BUSY right after init"
bool stillBusy() { return digitalRead(pins::DISPLAY_BUSY) == HIGH; }

// The smallest box around all changed bytes. The panel can only address whole bytes in x.
bool findChange(const uint8_t* picture, Area& area) {
    constexpr int ROW = WIDTH / 8;
    int left = ROW, right = -1, top = HEIGHT, bottom = -1;
    for (int y = 0; y < HEIGHT; ++y) {
        for (int x = 0; x < ROW; ++x) {
            if (picture[y * ROW + x] == shown[y * ROW + x]) continue;
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < top) top = y;
            bottom = y;
        }
    }
    if (right < 0) return false;
    area = {left * 8, top, (right - left + 1) * 8, bottom - top + 1};
    return true;
}

// Our pictures use 1 = black, the panel uses 1 = white. So `true` below means "as it is".
constexpr bool FLIP = true;

bool fullRefresh(const uint8_t* picture) {
    panel.writeImageForFullRefresh(picture, 0, 0, WIDTH, HEIGHT, FLIP);
    panel.refresh(false);
    partialCount = 0;
    return !stillBusy();
}

bool partialRefresh(const uint8_t* picture, const Area& a) {
    // WHY: the opposite picture goes into the "old" memory (0x26) on purpose,
    // see AI.md "DON'T remove the inverted picture before a partial refresh"
    panel.writeImagePart(picture, a.x, a.y, WIDTH, HEIGHT, a.x, a.y, a.w, a.h, FLIP);
    panel.writeImagePartToPrevious(picture, a.x, a.y, WIDTH, HEIGHT, a.x, a.y, a.w, a.h, !FLIP);
    panel.refresh(a.x, a.y, a.w, a.h);
    if (stillBusy()) return false;
    // Now both memories get the real picture. Otherwise the next refresh would drive this area again.
    panel.writeImagePartAgain(picture, a.x, a.y, WIDTH, HEIGHT, a.x, a.y, a.w, a.h, FLIP);
    panel.powerOff();
    ++partialCount;
    return !stillBusy();
}

bool tryToShow(const uint8_t* picture) {
    // WHY: a full refresh now and then, see AI.md "DON'T skip the regular full refresh"
    if (!shownIsKnown || partialCount >= MAX_PARTIAL_REFRESHES) return fullRefresh(picture);
    Area area;
    return !findChange(picture, area) || partialRefresh(picture, area);
}

}  // namespace

void begin() {
    // WHY: before init() and in this order, see AI.md "DON'T let the library set up SPI by itself"
    SPI.begin(pins::DISPLAY_CLK, -1, pins::DISPLAY_DIN, pins::DISPLAY_CS);
    panel.selectSPI(SPI, SPISettings(SPI_HZ, MSBFIRST, SPI_MODE0));
    startPanel();
}

bool working() { return !failed; }

bool show(const uint8_t* picture, int64_t nowMs) {
    // WHY: give up, wait, try again, see AI.md "DON'T wait for BUSY without a limit"
    if (failed && nowMs - failedAt < RETRY_AFTER_MS) return false;

    bool ok = false;
    if (!failed) ok = tryToShow(picture);
    if (!ok) {  // start the panel again and give it one more chance
        startPanel();
        ok = tryToShow(picture);
    }
    failed = !ok;
    if (failed) {
        failedAt = nowMs;
        shownIsKnown = false;
        Serial.println("display: BUSY stays high. Check the plugs first. Next try in 10 minutes.");
        return false;
    }
    memcpy(shown, picture, BUFFER_SIZE);
    shownIsKnown = true;
    return true;
}

}  // namespace epd
