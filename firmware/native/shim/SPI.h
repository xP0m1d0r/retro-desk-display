#pragma once
#include <stdint.h>

constexpr int MSBFIRST = 1, SPI_MODE0 = 0;

struct SPISettings {
    SPISettings(uint32_t clockHz = 1000000, int = MSBFIRST, int = SPI_MODE0) : clock(clockHz) {}
    uint32_t clock;
};

class SPIClass {
public:
    void begin(int sck = -99, int miso = -99, int mosi = -99, int cs = -99);
    void end() {}
    void beginTransaction(const SPISettings& settings);
    void endTransaction() {}
    uint8_t transfer(uint8_t value);
};
extern SPIClass SPI;
