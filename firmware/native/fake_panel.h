// A pretend SSD1683 display on the other end of the SPI bus. It understands the bytes that
// the real GxEPD2 library sends and keeps the picture that a real panel would show.
#pragma once
#include <stdint.h>

#include <vector>

struct FakePanel {
    static constexpr int ROW = 50, HEIGHT = 300;

    // What the firmware can see
    bool busyStuck = false;      // BUSY never goes low again after a refresh
    uint64_t timeUs = 0;

    // What the tests look at
    uint8_t newRam[ROW * HEIGHT];    // 0x24
    uint8_t oldRam[ROW * HEIGHT];    // 0x26
    uint8_t glass[ROW * HEIGHT];     // visible picture, 1 = white
    uint8_t driven[ROW * HEIGHT];    // pixels that the last refresh pushed
    int fullRefreshes = 0;
    int partialRefreshes = 0;
    int resets = 0;
    uint32_t fastestClock = 0;
    int sck = -1, miso = -1, mosi = -1, cs = -1;
    std::vector<int> misusedPins;    // pins that do not belong to the display

    void reset();
    void byte(uint8_t value);
    void execute();

    int levels[32] = {};
    uint8_t command = 0;
    int argument = 0;
    uint8_t args[8] = {};
    uint8_t updateMode = 0;
    int x0 = 0, x1 = 0, y0 = 0, y1 = 0, x = 0, y = 0;
    uint64_t busyUntilUs = 0;
};

extern FakePanel fakePanel;
