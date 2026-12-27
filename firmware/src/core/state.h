// The one place where the tasks meet. Everything is copied in and out under a short lock,
// and nobody holds the lock while waiting for the network, the display or the flash.
//
// WHY: copies instead of shared pointers, see AI.md "DON'T share data between tasks without core/state.h"
#pragma once
#include <functional>

#include "core/model.h"

struct Snapshot {
    Settings settings;
    Data data;
    NetStatus net;
    uint32_t urgent = 0;           // goes up when the display should react at once
    uint32_t settingsVersion = 0;
    bool safeMode = false;
};

struct Diagnostics {
    bool displayWorks = true;
    int wifiDbm = 0;
    char weather[24] = "not asked yet";
};

namespace state {

void read(Snapshot& out);

void setSettings(const Settings& s);      // only the web task calls this, after saving to flash
void setNet(const NetStatus& net);        // only the network task calls this
void setSafeMode(bool on);
void changeData(const std::function<void(Data&)>& change, bool urgent);

Diagnostics diagnostics();
void changeDiagnostics(const std::function<void(Diagnostics&)>& change);

// Somebody wants a restart. The display task does it between two refreshes.
enum class Restart { None, Plain, FactoryReset };
void requestRestart(Restart kind, const char* reason);
Restart restartRequest(char* reason, size_t size);

}  // namespace state
