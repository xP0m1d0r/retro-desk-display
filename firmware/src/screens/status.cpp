// Pages of the device itself: first setup, address after the start, safe mode.
#include <stdio.h>

#include "core/model.h"
#include "screens/painter.h"
#include "screens/screens.h"

namespace {

void field(Painter& p, int y, const char* label, const char* value) {
    p.text(Painter::MARGIN, y, Font::Small, label);
    p.text(Painter::MARGIN, y + 34, Font::Title, value);
}

}  // namespace

void drawSetup(Painter& p, const ScreenData& d) {
    const bool lost = d.settings.wifiName[0] != 0;
    const char* title = !lost ? "Let's set this up" : d.net.newNetwork ? "Joining your WiFi ..." : "WiFi is gone";
    p.text(Painter::MARGIN, 42, Font::Title, title);
    p.shapes().fillRect(Painter::MARGIN, 56, Painter::WIDTH - 2 * Painter::MARGIN, 2, 1);
    if (!d.net.setupOpen) {
        p.text(Painter::MARGIN, 160, Font::Body, "One moment, please ...");
        return;
    }
    if (d.net.newNetwork && d.net.joinFailed) {
        p.text(Painter::MARGIN, 80, Font::Small, "It did not work yet. Check the password.");
    } else {
        p.text(Painter::MARGIN, 80, Font::Small, "Join this WiFi with your phone:");
    }
    field(p, 112, "Name", d.net.setupName);
    field(p, 174, "Password", d.net.setupPassword);
    field(p, 236, "Then open", "http://192.168.4.1");
}

void drawAddress(Painter& p, const ScreenData& d) {
    p.text(Painter::MARGIN, 42, Font::Title, "Connected");
    p.shapes().fillRect(Painter::MARGIN, 56, Painter::WIDTH - 2 * Painter::MARGIN, 2, 1);
    p.text(Painter::MARGIN, 100, Font::Small, "Settings page, open it in your browser:");
    p.text(Painter::MARGIN, 144, Font::Title, "retro-display.local");
    p.text(Painter::MARGIN, 190, Font::Small, "or");
    char line[32];
    snprintf(line, sizeof(line), "http://%s", d.net.ip);
    p.text(Painter::MARGIN, 230, Font::Title, line);
}

void drawSafeMode(Painter& p, const ScreenData& d) {
    p.text(Painter::MARGIN, 42, Font::Title, "Safe mode");
    p.shapes().fillRect(Painter::MARGIN, 56, Painter::WIDTH - 2 * Painter::MARGIN, 2, 1);
    p.paragraph(Painter::MARGIN, 96, Font::Body,
                "The software crashed three times in a row, so the screens are off. "
                "The settings page still works:",
                Painter::WIDTH - 2 * Painter::MARGIN, true);
    p.text(Painter::MARGIN, 226, Font::Title, "retro-display.local");
    if (d.net.setupOpen) {
        char line[64];
        snprintf(line, sizeof(line), "WiFi %s, password %s", d.net.setupName, d.net.setupPassword);
        p.text(Painter::MARGIN, 262, Font::Small, line);
    } else if (d.net.ip[0]) {
        p.text(Painter::MARGIN, 262, Font::Small, d.net.ip);
    }
}
