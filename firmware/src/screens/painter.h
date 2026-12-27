// Text and simple shapes in black and white, on any Adafruit_GFX canvas.
#pragma once
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

enum class Font { Small, Body, Title, Big };   // capital letters: 14, 19, 25, 36 px high
enum class Digits { Small, Medium, Large };    // 50, 88, 128 px high
enum class Align { Left, Center, Right };

class Painter {
public:
    static constexpr int WIDTH = 400;
    static constexpr int HEIGHT = 300;
    static constexpr int MARGIN = 20;
    // The top right corner belongs to the WiFi symbol: keep x >= CORNER_X, y < CORNER_Y free.
    static constexpr int CORNER_X = 352;
    static constexpr int CORNER_Y = 44;

    explicit Painter(GFXcanvas1& canvas);

    // y is the baseline. Text that is wider than maxWidth is cut and ends in "...".
    // Returns the width that was drawn.
    int text(int x, int y, Font font, const char* s, Align align = Align::Left, int maxWidth = WIDTH - 2 * MARGIN);
    int textWidth(Font font, const char* s);

    // Breaks the text into lines that fit. Returns the number of lines the whole text needs;
    // draws them only when `draw` is true. y is the baseline of the first line.
    // When maxLines is reached, the last line ends in "...".
    int paragraph(int x, int y, Font font, const char* s, int maxWidth, bool draw, int maxLines = 99);
    int lineHeight(Font font) const;

    // Digits, ':', '-' and the degree sign ("\xC2\xB0"). Other characters are skipped.
    int digits(int x, int y, Digits size, const char* s, Align align = Align::Left);
    int digitsWidth(Digits size, const char* s);

    // Lines, boxes and circles. Colors: 1 = black, 0 = white.
    GFXcanvas1& shapes() { return canvas_; }

private:
    void select(Font font);
    void clean(char* out, size_t size, const char* s);

    GFXcanvas1& canvas_;
    U8G2_FOR_ADAFRUIT_GFX u8g2_;
};
