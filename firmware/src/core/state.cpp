#include "core/state.h"

#include <string.h>

#include <mutex>

#include "core/text.h"

namespace state {

namespace {

std::mutex mutex;
Snapshot current;
Diagnostics diag;
Restart restart = Restart::None;
char restartReason[48] = "";

using Lock = std::lock_guard<std::mutex>;

}  // namespace

void read(Snapshot& out) {
    Lock lock(mutex);
    out = current;
}

void setSettings(const Settings& s) {
    Lock lock(mutex);
    current.settings = s;
    ++current.settingsVersion;
    ++current.urgent;
}

void setNet(const NetStatus& net) {
    Lock lock(mutex);
    const NetStatus& old = current.net;
    // Not in this list: the bars. See DrawKey in core/logic.h.
    if (old.connected != net.connected || old.setupOpen != net.setupOpen || old.joinFailed != net.joinFailed ||
        old.newNetwork != net.newNetwork || strcmp(old.ip, net.ip) != 0) {
        ++current.urgent;
    }
    current.net = net;
}

void setSafeMode(bool on) {
    Lock lock(mutex);
    current.safeMode = on;
}

void changeData(const std::function<void(Data&)>& change, bool urgent) {
    Lock lock(mutex);
    change(current.data);
    if (urgent) ++current.urgent;
}

Diagnostics diagnostics() {
    Lock lock(mutex);
    return diag;
}

void changeDiagnostics(const std::function<void(Diagnostics&)>& change) {
    Lock lock(mutex);
    change(diag);
}

void requestRestart(Restart kind, const char* reason) {
    Lock lock(mutex);
    if (restart == Restart::FactoryReset) return;  // nothing may turn this into a plain restart
    restart = kind;
    text::copy(restartReason, sizeof(restartReason), reason);
}

Restart restartRequest(char* reason, size_t size) {
    Lock lock(mutex);
    text::copy(reason, size, restartReason);
    return restart;
}

}  // namespace state
