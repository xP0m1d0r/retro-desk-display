// The format of the big digits. tools/make_digits.py writes it.
#pragma once
#include <stdint.h>

struct DigitGlyph {
    uint8_t character;  // Latin-1 code: '0'-'9', ':', '-', 0xB0 (degree)
    uint8_t width;
    uint8_t height;
    int16_t left;       // first pixel, counted from the pen position
    int16_t top;        // first row, counted from the baseline (negative is up)
    uint8_t advance;
    const uint8_t* bits;
};

struct DigitFont {
    const DigitGlyph* glyphs;
    uint8_t count;
    uint8_t height;  // height of a digit in pixels
};
