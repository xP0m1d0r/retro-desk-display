#include "core/logic.h"

#include <initializer_list>

#include "screens/screen.h"

namespace logic {

const char* name(FetchResult result) {
    switch (result) {
        case FetchResult::Ok: return "ok";
        case FetchResult::NoConnection: return "no connection";
        case FetchResult::Timeout: return "timeout";
        case FetchResult::TooBig: return "answer too big";
        case FetchResult::RateLimited: return "too many requests";
        case FetchResult::HttpError: return "server error";
        case FetchResult::BadData: return "answer not usable";
    }
    return "?";
}

void FetchTimer::finished(int64_t now, FetchResult result, int64_t interval, uint32_t random) {
    int64_t wait = interval;
    if (result == FetchResult::Ok) {
        failures_ = 0;
    } else {
        if (failures_ < 30) ++failures_;
        const int64_t growing = MINUTE << (failures_ < 6 ? failures_ - 1 : 5);  // 1, 2, 4 ... 32 minutes
        // A server that says "too many requests" gets the full pause at once.
        if (result != FetchResult::RateLimited && growing < interval) wait = growing;
    }
    next_ = now + wait + random % (wait / 6);
}

Freshness freshness(int64_t receivedAt, int64_t now) {
    const int64_t age = now - receivedAt;
    if (age >= 6 * HOUR) return Freshness::TooOld;
    return age >= 90 * MINUTE ? Freshness::Old : Freshness::Fresh;
}

// ---- WiFi ---------------------------------------------------------------------------------

void WifiPlan::nameChanged() {
    joining_ = false;
    joinFailed_ = false;
    keepSetup_ = true;
}

WifiPlan::Action WifiPlan::step(int64_t now, bool haveName, bool connected, int setupGuests) {
    if (connected) {
        offlineSince_ = now;
        joining_ = joinFailed_ = keepSetup_ = false;
        if (!setupOpen_) return Action::None;
        setupOpen_ = false;
        return Action::CloseSetup;
    }
    const bool offlineTooLong = now - offlineSince_ >= 10 * MINUTE;
    if (!setupOpen_ && (!haveName || keepSetup_ || offlineTooLong)) {
        setupOpen_ = true;
        return Action::OpenSetup;
    }
    if (!haveName) return Action::None;
    // Joining moves the radio to other channels and throws setup guests out, so it gets
    // rarer while somebody is using the setup page.
    const int64_t pause = setupOpen_ && setupGuests > 0 ? 2 * MINUTE : 30 * SECOND;
    if (joining_ && now - lastJoin_ < pause) return Action::None;
    joinFailed_ = joining_;
    joining_ = true;
    lastJoin_ = now;
    return Action::Join;
}

void SignalBars::add(int64_t now, int dbm) {
    if (windowStart_ < 0) windowStart_ = now;
    sum_ += dbm;
    ++count_;
    const bool windowDone = now - windowStart_ >= MINUTE;
    if (known_ && !windowDone) return;

    const int average = sum_ / count_;
    static const int limits[] = {-85, -75, -67, -58};  // from here on: 1, 2, 3, 4 bars
    constexpr int MARGIN = 3;
    uint8_t bars = 0;
    for (int i = 0; i < 4; ++i) {
        // A bar appears a little later and disappears a little later.
        const int limit = !known_ ? limits[i] : (bars_ > i ? limits[i] - MARGIN : limits[i] + MARGIN);
        if (average >= limit) bars = static_cast<uint8_t>(i + 1);
    }
    bars_ = bars;
    known_ = true;
    if (windowDone) {
        windowStart_ = now;
        sum_ = count_ = 0;
    }
}

bool RoamCheck::shouldScan(int64_t now, int dbm) {
    if (checked_ || now - connectedAt_ < 20 * SECOND) return false;
    checked_ = true;
    if (dbm > -70) return false;
    if (lastScan_ >= 0 && now - lastScan_ < 30 * MINUTE) return false;  // no hopping back and forth
    lastScan_ = now;
    return true;
}

// ---- Staying alive ------------------------------------------------------------------------

namespace {
constexpr uint32_t CRASH_MAGIC = 0x52444331;

uint32_t checksumOf(const CrashRecord& r) {
    uint32_t sum = r.magic;
    for (uint32_t value : {r.clockSeconds, r.crashSeconds[0], r.crashSeconds[1], r.crashSeconds[2], r.crashes,
                           r.wasSafeMode}) {
        sum = (sum ^ value) * 16777619u;
    }
    return sum;
}
}  // namespace

void CrashGuard::seal() { r_.checksum = checksumOf(r_); }

CrashGuard::Start CrashGuard::start(bool lastResetWasCrash) {
    // After a power cut this memory holds random bits. The checksum finds that out.
    const bool usable = r_.magic == CRASH_MAGIC && r_.checksum == checksumOf(r_);
    if (!usable || !lastResetWasCrash) {
        r_ = CrashRecord{CRASH_MAGIC, 0, {0, 0, 0}, 0, 0, 0};
    }
    if (lastResetWasCrash) {
        r_.crashSeconds[2] = r_.crashSeconds[1];
        r_.crashSeconds[1] = r_.crashSeconds[0];
        r_.crashSeconds[0] = r_.clockSeconds;
        ++r_.crashes;
    }
    base_ = r_.clockSeconds;
    const bool tooMany = r_.crashes >= 3 && r_.crashSeconds[0] - r_.crashSeconds[2] <= 300;
    const Start result = r_.wasSafeMode ? Start::SafeWithoutDisplay : tooMany ? Start::Safe : Start::Normal;
    r_.wasSafeMode = result != Start::Normal;
    seal();
    return result;
}

void CrashGuard::tick(uint32_t uptimeSeconds) {
    r_.clockSeconds = base_ + uptimeSeconds;
    seal();
}

bool HeapWatch::restartNeeded(int64_t now, size_t largestFreeBlock) {
    // The TLS receive buffer needs about 17 KB in one piece.
    if (largestFreeBlock >= 20 * 1024) {
        lowSince_ = -1;
        return false;
    }
    if (lowSince_ < 0) lowSince_ = now;
    return now - lowSince_ >= 10 * MINUTE;
}

bool HoldButton::heldFor(int64_t now, bool down, int64_t duration) {
    if (!down) {
        wasUp_ = true;
        fired_ = false;
        since_ = -1;
        return false;
    }
    if (!wasUp_ || fired_) return false;
    if (since_ < 0) since_ = now;
    if (now - since_ < duration) return false;
    fired_ = true;
    return true;
}

// ---- What to show -------------------------------------------------------------------------

int pickPage(int64_t minute, const ScreenData& d) {
    if (d.settings.wifiName[0] == 0 || d.net.newNetwork) return PAGE_SETUP;
    // The home WiFi is gone for a while: take turns between the clock and the setup page.
    if (d.net.setupOpen && minute % 2 == 1) return PAGE_SETUP;

    int pages[SCREEN_COUNT_MAX];
    int count = 0;
    for (size_t i = 0; i < SCREEN_COUNT; ++i) {
        if ((d.settings.screens & (1u << i)) && SCREENS[i].hasContent(d)) pages[count++] = static_cast<int>(i);
    }
    if (count == 0) {  // only empty screens are on: show the first of them, it explains what is missing
        for (size_t i = 0; i < SCREEN_COUNT; ++i) {
            if (d.settings.screens & (1u << i)) return static_cast<int>(i);
        }
        return 0;
    }
    const int64_t turn = d.settings.rotateMinutes * MINUTE;
    if (d.data.message.text[0] && d.uptimeMs - d.data.message.receivedUptimeMs < turn) {  // new message first
        for (int i = 0; i < count; ++i) {
            if (SCREENS[pages[i]].showsMessage) return pages[i];
        }
    }
    return pages[(minute / d.settings.rotateMinutes) % count];
}

}  // namespace logic
