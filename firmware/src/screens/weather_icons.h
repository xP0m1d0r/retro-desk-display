// Weather symbols, drawn from circles and lines. No picture files, no foreign artwork.
#pragma once
#include "sources/weather.h"

class Painter;

// About 124 x 110 pixels around the center (cx, cy).
void drawSky(Painter& p, int cx, int cy, weather::Sky sky, bool isDay);
