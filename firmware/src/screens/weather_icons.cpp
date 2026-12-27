#include "screens/weather_icons.h"

#include <math.h>

#include "screens/painter.h"

namespace {

constexpr int STROKE = 6;

void thickLine(GFXcanvas1& g, float x0, float y0, float x1, float y1, int width) {
    const int steps = static_cast<int>(fmaxf(fabsf(x1 - x0), fabsf(y1 - y0))) + 1;
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / steps;
        g.fillCircle(lroundf(x0 + (x1 - x0) * t), lroundf(y0 + (y1 - y0) * t), width / 2, 1);
    }
}

void sun(GFXcanvas1& g, int cx, int cy, int radius, int rayStart, int rayEnd) {
    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) * 3.14159265f / 4;
        thickLine(g, cx + cosf(angle) * rayStart, cy + sinf(angle) * rayStart, cx + cosf(angle) * rayEnd,
                  cy + sinf(angle) * rayEnd, STROKE);
    }
    g.fillCircle(cx, cy, radius, 1);
    g.fillCircle(cx, cy, radius - STROKE, 0);
}

void moon(GFXcanvas1& g, int cx, int cy, int radius) {
    // A disc minus a second disc, drawn row by row so the background stays untouched.
    const int cutX = cx + radius / 2, cutY = cy - radius / 3;
    const int cutRadius = radius * 5 / 6;
    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            const int px = cx + x, py = cy + y;
            const int dx = px - cutX, dy = py - cutY;
            if (x * x + y * y <= radius * radius && dx * dx + dy * dy > cutRadius * cutRadius) g.drawPixel(px, py, 1);
        }
    }
}

// The outline appears because the same cloud is drawn twice: big in black, smaller in white.
void cloud(GFXcanvas1& g, int cx, int cy) {
    for (int pass = 0; pass < 2; ++pass) {
        const int inset = pass * STROKE;
        const int color = pass == 0 ? 1 : 0;
        g.fillCircle(cx - 30, cy + 8, 22 - inset, color);
        g.fillCircle(cx - 4, cy - 8, 31 - inset, color);
        g.fillCircle(cx + 31, cy + 5, 25 - inset, color);
        g.fillRect(cx - 30, cy + 8 + (pass ? -6 : 0), 62, 23 - inset + (pass ? 6 : 0), color);
    }
}

}  // namespace

void drawSky(Painter& p, int cx, int cy, weather::Sky sky, bool isDay) {
    GFXcanvas1& g = p.shapes();
    using weather::Sky;
    switch (sky) {
        case Sky::Clear:
            if (isDay) {
                sun(g, cx, cy, 27, 40, 52);
            } else {
                moon(g, cx, cy, 44);
            }
            break;
        case Sky::PartlyCloudy:
            if (isDay) {
                sun(g, cx + 26, cy - 18, 21, 31, 40);
            } else {
                moon(g, cx + 34, cy - 26, 26);
            }
            cloud(g, cx - 6, cy + 18);
            break;
        case Sky::Cloudy:
        case Sky::Unknown:
            cloud(g, cx, cy + 4);
            break;
        case Sky::Fog:
            cloud(g, cx, cy - 14);
            for (int i = 0; i < 2; ++i) {
                thickLine(g, cx - 46 + i * 14, cy + 32 + i * 16, cx + 36 + i * 12, cy + 32 + i * 16, STROKE);
            }
            break;
        case Sky::Drizzle:
        case Sky::Rain: {
            cloud(g, cx, cy - 14);
            const int length = sky == Sky::Rain ? 20 : 7;
            for (int i = 0; i < 3; ++i) {
                const int x = cx - 24 + i * 27;
                thickLine(g, x, cy + 30, x - length * 0.4f, cy + 30 + length, STROKE);
            }
            break;
        }
        case Sky::Snow:
            cloud(g, cx, cy - 14);
            for (int i = 0; i < 3; ++i) {
                const int x = cx - 28 + i * 28, y = cy + 38;
                for (int arm = 0; arm < 3; ++arm) {
                    const float angle = static_cast<float>(arm) * 3.14159265f / 3;
                    thickLine(g, x - cosf(angle) * 8, y - sinf(angle) * 8, x + cosf(angle) * 8, y + sinf(angle) * 8, 3);
                }
            }
            break;
        case Sky::Storm:
            cloud(g, cx, cy - 14);
            g.fillTriangle(cx + 8, cy + 6, cx - 16, cy + 36, cx + 4, cy + 36, 1);
            g.fillTriangle(cx - 6, cy + 54, cx + 18, cy + 26, cx - 2, cy + 26, 1);
            break;
    }
}
