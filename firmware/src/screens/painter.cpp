#include "screens/painter.h"

#include <stdio.h>
#include <string.h>

#include "core/text.h"
#include "fonts/digits.h"

namespace {

struct FontInfo {
    const uint8_t* data;
    uint8_t lineHeight;
};

const FontInfo& infoFor(Font font) {
    static const FontInfo fonts[] = {
        {u8g2_font_helvB14_te, 20},
        {u8g2_font_helvB18_te, 27},
        {u8g2_font_helvB24_te, 35},
        {u8g2_font_fub35_tf, 50},
    };
    return fonts[static_cast<int>(font)];
}

const DigitFont& infoFor(Digits size) {
    static const DigitFont* const sizes[] = {&Digits50, &Digits88, &Digits128};
    return *sizes[static_cast<int>(size)];
}

const DigitGlyph* findGlyph(const DigitFont& font, uint32_t c) {
    for (int i = 0; i < font.count; ++i) {
        if (font.glyphs[i].character == c) return &font.glyphs[i];
    }
    return nullptr;
}

}  // namespace

Painter::Painter(GFXcanvas1& canvas) : canvas_(canvas) {
    u8g2_.begin(canvas_);
    u8g2_.setForegroundColor(1);
}

void Painter::select(Font font) {
    u8g2_.setFont(infoFor(font).data);
    // WHY: after every setFont, see AI.md "DON'T set a font without setFontMode(1)"
    u8g2_.setFontMode(1);
}

// WHY: every text goes through here, see AI.md "DON'T draw text without measuring it"
void Painter::clean(char* out, size_t size, const char* s) {
    out[0] = 0;
    while (const uint32_t c = text::nextChar(s)) {
        const bool drawable = c == '\n' || (c <= 0xFFFF && u8g2_IsGlyph(&u8g2_.u8g2, static_cast<uint16_t>(c)));
        if (drawable) {
            if (!text::append(out, size, c)) return;
            continue;
        }
        char replacement[4];
        text::fallback(c, replacement);
        for (const char* p = replacement; *p;) {
            if (!text::append(out, size, text::nextChar(p))) return;
        }
    }
}

int Painter::textWidth(Font font, const char* s) {
    select(font);
    char line[256];
    clean(line, sizeof(line), s);
    return u8g2_.getUTF8Width(line);
}

int Painter::text(int x, int y, Font font, const char* s, Align align, int maxWidth) {
    select(font);
    char line[256];
    clean(line, sizeof(line), s);
    int width = u8g2_.getUTF8Width(line);
    if (width > maxWidth) {
        // Take characters off the end until the rest fits together with the dots.
        char shorter[sizeof(line) + 3];
        size_t length = strlen(line);
        do {
            if (length > 0) --length;
            while (length > 0 && (static_cast<uint8_t>(line[length]) & 0xC0) == 0x80) --length;
            size_t end = length;
            while (end > 0 && line[end - 1] == ' ') --end;
            memcpy(shorter, line, end);
            strcpy(shorter + end, "...");
            width = u8g2_.getUTF8Width(shorter);
        } while (width > maxWidth && length > 0);
        text::copy(line, sizeof(line), shorter);
    }
    if (align == Align::Center) x -= width / 2;
    if (align == Align::Right) x -= width;
    u8g2_.drawUTF8(x, y, line);
    return width;
}

int Painter::lineHeight(Font font) const { return infoFor(font).lineHeight; }

int Painter::paragraph(int x, int y, Font font, const char* s, int maxWidth, bool draw, int maxLines) {
    select(font);
    char all[1024];
    clean(all, sizeof(all), s);

    int lines = 0;
    const char* p = all;
    while (*p) {
        char line[256] = "";
        size_t keep = 0;          // bytes of `line` up to the last good place to break
        const char* rest = p;     // where the next line starts if we break there
        const char* q = p;
        bool full = false;
        while (*q && *q != '\n') {
            const char* before = q;
            const uint32_t c = text::nextChar(q);
            if (c == ' ') {
                keep = strlen(line);
                rest = q;
            }
            const size_t used = strlen(line);
            if (!text::append(line, sizeof(line), c) || u8g2_.getUTF8Width(line) > maxWidth) {
                if (c == ' ') {  // only the space hangs over
                    full = true;
                    break;
                }
                line[used] = 0;
                if (keep == 0) {  // one very long word: break inside it
                    keep = used;
                    rest = before == p ? q : before;
                }
                full = true;
                break;
            }
        }
        if (full) {
            line[keep] = 0;
        } else {
            rest = *q == '\n' ? q + 1 : q;
        }
        const int baseline = y + lines * lineHeight(font);
        if (draw && lines + 1 == maxLines && *rest) {
            char last[sizeof(line) + 3];
            snprintf(last, sizeof(last), "%s...", line);
            text(x, baseline, font, last, Align::Left, maxWidth);
            return maxLines;
        }
        if (draw) u8g2_.drawUTF8(x, baseline, line);
        ++lines;
        p = rest;
    }
    return lines;
}

int Painter::digitsWidth(Digits size, const char* s) {
    int width = 0;
    while (const uint32_t c = text::nextChar(s)) {
        if (const DigitGlyph* glyph = findGlyph(infoFor(size), c)) width += glyph->advance;
    }
    return width;
}

int Painter::digits(int x, int y, Digits size, const char* s, Align align) {
    const int width = digitsWidth(size, s);
    if (align == Align::Center) x -= width / 2;
    if (align == Align::Right) x -= width;
    while (const uint32_t c = text::nextChar(s)) {
        const DigitGlyph* glyph = findGlyph(infoFor(size), c);
        if (!glyph) continue;
        canvas_.drawBitmap(x + glyph->left, y + glyph->top, glyph->bits, glyph->width, glyph->height, 1);
        x += glyph->advance;
    }
    return width;
}
