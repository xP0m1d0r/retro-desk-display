// The only file pair that talks to the display. It takes a finished picture and shows it.
#pragma once
#include <stdint.h>

namespace epd {

constexpr int WIDTH = 400;
constexpr int HEIGHT = 300;
constexpr int BUFFER_SIZE = WIDTH / 8 * HEIGHT;

// WHY: 2 MHz, set only here, see AI.md "DON'T raise the SPI clock above 2 MHz"
constexpr uint32_t SPI_HZ = 2000000;

constexpr int MAX_PARTIAL_REFRESHES = 50;
constexpr int64_t RETRY_AFTER_MS = 10 * 60 * 1000;

void begin();

// Shows the picture (1 bit per pixel, 1 = black, already turned for the panel).
// Refreshes only the area that changed. Returns false when the display did not take it;
// then call show() again later, it tries again by itself every 10 minutes.
bool show(const uint8_t* picture, int64_t nowMs);

bool working();

}  // namespace epd
