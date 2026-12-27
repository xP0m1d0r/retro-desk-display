// The functions of all screens. screens.cpp puts them into the list.
#pragma once

struct ScreenData;
class Painter;

bool clockHasContent(const ScreenData& d);
void drawClock(Painter& p, const ScreenData& d);

bool weatherHasContent(const ScreenData& d);
void drawWeather(Painter& p, const ScreenData& d);

bool messageHasContent(const ScreenData& d);
void drawMessage(Painter& p, const ScreenData& d);

// Pages the user cannot switch off (status.cpp).
void drawSetup(Painter& p, const ScreenData& d);
void drawAddress(Painter& p, const ScreenData& d);
void drawSafeMode(Painter& p, const ScreenData& d);
