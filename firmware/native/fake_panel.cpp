#include "fake_panel.h"

#include <Arduino.h>
#include <SPI.h>

#include "pins.h"

FakePanel fakePanel;
FakeSerial Serial;
SPIClass SPI;

void FakePanel::reset() {
    *this = FakePanel();
    // Real memory holds noise after power on.
    for (int i = 0; i < ROW * HEIGHT; ++i) {
        newRam[i] = static_cast<uint8_t>(i * 7);
        oldRam[i] = static_cast<uint8_t>(i * 13);
        glass[i] = static_cast<uint8_t>(i * 31);
        driven[i] = 0;
    }
}

void FakePanel::byte(uint8_t value) {
    if (levels[pins::DISPLAY_CS] != LOW) return;  // not selected
    if (levels[pins::DISPLAY_DC] == LOW) {
        command = value;
        argument = 0;
        if (command == 0x20) execute();
        return;
    }
    if (command == 0x24 || command == 0x26) {
        if (y >= HEIGHT || x >= ROW) return;
        (command == 0x24 ? newRam : oldRam)[y * ROW + x] = value;
        if (++x > x1) {
            x = x0;
            if (++y > y1) y = y0;
        }
        return;
    }
    if (argument < 8) args[argument++] = value;
    switch (command) {
        case 0x22: updateMode = value; break;
        case 0x44: x0 = args[0]; x1 = args[1]; break;
        case 0x45: y0 = args[0] + 256 * args[1]; y1 = args[2] + 256 * args[3]; break;
        case 0x4E: x = args[0]; break;
        case 0x4F: y = args[0] + 256 * args[1]; break;
        default: break;
    }
}

void FakePanel::execute() {
    uint64_t duration = 100000;  // power on or off
    if (updateMode == 0xF7 || updateMode == 0xD7) {
        for (int i = 0; i < ROW * HEIGHT; ++i) {
            driven[i] = 0xFF;
            glass[i] = newRam[i];
        }
        ++fullRefreshes;
        duration = 2600000;
    } else if (updateMode == 0xFC) {
        // A partial refresh pushes only pixels that differ between the two memories,
        // on the whole panel, no matter which window was written last.
        for (int i = 0; i < ROW * HEIGHT; ++i) {
            driven[i] = newRam[i] ^ oldRam[i];
            glass[i] = static_cast<uint8_t>((glass[i] & ~driven[i]) | (newRam[i] & driven[i]));
        }
        ++partialRefreshes;
        duration = 400000;
    }
    busyUntilUs = timeUs + duration;
}

void pinMode(int, int) {}

void digitalWrite(int pin, int level) {
    if (pin < pins::DISPLAY_DIN || pin > pins::DISPLAY_BUSY) fakePanel.misusedPins.push_back(pin);
    if (pin == pins::DISPLAY_RST && level == LOW && fakePanel.levels[pin] != LOW) {
        ++fakePanel.resets;
        fakePanel.busyUntilUs = 0;
    }
    fakePanel.levels[pin & 31] = level;
}

int digitalRead(int pin) {
    if (pin != pins::DISPLAY_BUSY) return LOW;
    const bool busy = fakePanel.timeUs < fakePanel.busyUntilUs;
    // Stuck means: it hangs after a command. Right after a reset it still looks idle.
    return busy || (fakePanel.busyStuck && fakePanel.busyUntilUs > 0) ? HIGH : LOW;
}

void delay(unsigned long ms) { fakePanel.timeUs += ms * 1000; }
unsigned long micros() { return static_cast<unsigned long>(fakePanel.timeUs); }
unsigned long millis() { return static_cast<unsigned long>(fakePanel.timeUs / 1000); }

void SPIClass::begin(int sck, int miso, int mosi, int cs) {
    if (sck == -99) return;  // begin() without pins keeps the ones that are set
    fakePanel.sck = sck;
    fakePanel.miso = miso;
    fakePanel.mosi = mosi;
    fakePanel.cs = cs;
}

void SPIClass::beginTransaction(const SPISettings& settings) {
    if (settings.clock > fakePanel.fastestClock) fakePanel.fastestClock = settings.clock;
}

uint8_t SPIClass::transfer(uint8_t value) {
    fakePanel.byte(value);
    return 0;
}
