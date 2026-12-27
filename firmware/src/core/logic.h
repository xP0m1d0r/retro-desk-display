// The decisions of the firmware as small pure classes: time goes in, a decision comes out.
// No Arduino, no hardware, so tools/test_all.sh can play through days in a millisecond.
//
// WHY: all times are 64 bit, see AI.md "DON'T use millis() for anything that lasts"
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "core/model.h"

namespace logic {

constexpr int64_t SECOND = 1000;
constexpr int64_t MINUTE = 60 * SECOND;
constexpr int64_t HOUR = 60 * MINUTE;

// ---- Internet data ----------------------------------------------------------------------

enum class FetchResult { Ok, NoConnection, Timeout, TooBig, RateLimited, HttpError, BadData };
const char* name(FetchResult result);

// When to ask an API again. Works for any source.
class FetchTimer {
public:
    bool due(int64_t now) const { return now >= next_; }
    void askNow() { next_ = 0; }
    // `random` is any random number. It spreads the requests of many devices.
    void finished(int64_t now, FetchResult result, int64_t interval, uint32_t random);
    int failures() const { return failures_; }

private:
    int64_t next_ = 0;
    int failures_ = 0;
};

enum class Freshness { Fresh, Old, TooOld };
Freshness freshness(int64_t receivedAt, int64_t now);

// ---- WiFi ---------------------------------------------------------------------------------

// Decides when to join the home WiFi and when to open or close the setup WiFi.
class WifiPlan {
public:
    enum class Action { None, Join, OpenSetup, CloseSetup };
    Action step(int64_t now, bool haveName, bool connected, int setupGuests);
    void nameChanged();
    bool setupOpen() const { return setupOpen_; }
    bool joinFailed() const { return joinFailed_; }
    bool newNetwork() const { return keepSetup_; }

private:
    bool setupOpen_ = false;
    bool keepSetup_ = false;  // until the first success with a new name
    bool joining_ = false;
    bool joinFailed_ = false;
    int64_t offlineSince_ = 0;
    int64_t lastJoin_ = 0;
};

// Turns a jumpy signal into calm bars.
class SignalBars {
public:
    void add(int64_t now, int dbm);
    void reset() { *this = SignalBars(); }
    uint8_t bars() const { return bars_; }

private:
    int64_t windowStart_ = -1;
    int32_t sum_ = 0;
    int32_t count_ = 0;
    uint8_t bars_ = 0;
    bool known_ = false;
};

// Decides whether to look for a stronger access point, and whether to move there.
class RoamCheck {
public:
    void connected(int64_t now) { connectedAt_ = now; checked_ = false; }
    bool shouldScan(int64_t now, int dbm);
    static bool worthMoving(int currentDbm, int bestDbm) { return bestDbm >= currentDbm + 8; }

private:
    int64_t connectedAt_ = 0;
    int64_t lastScan_ = -1;
    bool checked_ = true;
};

// ---- Staying alive ------------------------------------------------------------------------

// Lives in memory that survives a crash but not a power cut.
struct CrashRecord {
    uint32_t magic;
    uint32_t clockSeconds;      // running time, added up over crashes
    uint32_t crashSeconds[3];   // when the last crashes happened on that clock, newest first
    uint32_t crashes;           // since the last clean start
    uint32_t wasSafeMode;       // the start before this one was in safe mode
    uint32_t checksum;
};

class CrashGuard {
public:
    // SafeWithoutDisplay: even the safe mode crashed, so drawing itself may be the problem.
    enum class Start { Normal, Safe, SafeWithoutDisplay };

    explicit CrashGuard(CrashRecord& record) : r_(record) {}
    // Call once at start. 3 crashes in 5 minutes lead to safe mode, a clean restart leaves it.
    Start start(bool lastResetWasCrash);
    void tick(uint32_t uptimeSeconds);  // call about once a second
    uint32_t crashes() const { return r_.crashes; }

private:
    void seal();
    CrashRecord& r_;
    uint32_t base_ = 0;
};

// Asks for a restart only after memory has been short for a while.
class HeapWatch {
public:
    bool restartNeeded(int64_t now, size_t largestFreeBlock);

private:
    int64_t lowSince_ = -1;
};

class HoldButton {
public:
    // True exactly once, after the button was down for the whole time.
    bool heldFor(int64_t now, bool down, int64_t duration);

private:
    int64_t since_ = -1;
    bool wasUp_ = false;
    bool fired_ = false;
};

// ---- What to show -------------------------------------------------------------------------

constexpr int PAGE_SETUP = 100;
constexpr int PAGE_ADDRESS = 101;
constexpr int PAGE_SAFE_MODE = 102;

// Which page belongs on the display right now. `minute` counts up once per minute.
int pickPage(int64_t minute, const ScreenData& d);

// WHY: the WiFi bars are missing here on purpose,
// see AI.md "DON'T redraw because the WiFi signal changed"
struct DrawKey {
    int64_t minute = -1;
    int page = -1;
    uint32_t urgent = 0;  // counts messages, settings and connection changes
    bool operator==(const DrawKey& o) const { return minute == o.minute && page == o.page && urgent == o.urgent; }
};

}  // namespace logic
