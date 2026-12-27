// A tiny stand-in for the Arduino core, so that the screens, the display driver and the
// real display libraries compile on a computer. Used by the simulator and the tests only.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "Print.h"

using std::max;
using std::min;
typedef bool boolean;
typedef uint8_t byte;
class __FlashStringHelper;
class String : public std::string {
public:
    using std::string::string;
};

#define PROGMEM
#define radians(degrees) ((degrees) * M_PI / 180)
#define F(text) (text)
#define pgm_read_byte(address) (*reinterpret_cast<const uint8_t*>(address))
#define pgm_read_word(address) (*reinterpret_cast<const uint16_t*>(address))
#define pgm_read_dword(address) (*reinterpret_cast<const uint32_t*>(address))
#define pgm_read_pointer(address) (*reinterpret_cast<void* const*>(address))

constexpr int LOW = 0, HIGH = 1, INPUT = 0, OUTPUT = 1, INPUT_PULLUP = 2;

// fake_panel.cpp implements these: a pretend display with pretend time.
void pinMode(int pin, int mode);
void digitalWrite(int pin, int level);
int digitalRead(int pin);
void delay(unsigned long ms);
unsigned long micros();
unsigned long millis();
inline void yield() {}

struct FakeSerial {
    void begin(unsigned long) {}
    template <typename T> void print(T) {}
    template <typename T> void println(T) {}
};
extern FakeSerial Serial;
