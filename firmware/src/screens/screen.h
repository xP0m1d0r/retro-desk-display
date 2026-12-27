// A screen is one file with one draw function: data in, picture out.
// It knows nothing about WiFi, web requests or the display driver.
#pragma once
#include <stddef.h>

struct ScreenData;
class Painter;

struct Screen {
    const char* id;     // used in the settings, never change it later
    const char* title;  // shown on the settings page
    bool (*hasContent)(const ScreenData& d);  // false: skip this screen for now
    void (*draw)(Painter& p, const ScreenData& d);
    bool showsMessage;  // true: jump here when a new message arrives
};

constexpr size_t SCREEN_COUNT_MAX = 32;  // the settings keep one bit per screen
extern const Screen SCREENS[];           // the list is in screens.cpp
extern const size_t SCREEN_COUNT;

// Draws one complete picture: background, page, WiFi symbol, inversion.
// `page` is an index into SCREENS or one of the logic::PAGE_ numbers.
void drawPage(Painter& p, int page, const ScreenData& d);
