// Asks the web APIs in SOURCES, one after the other, and puts the answers into core/state.
#pragma once
#include "core/http_get.h"
#include "core/logic.h"
#include "core/state.h"
#include "sources/source.h"

class Fetcher {
public:
    // Call about once a second while the device is online. Asks at most one API per call.
    void step(Connection& connection, const Moment& now, uint32_t random);
    int failures(size_t source) const { return timers_[source].failures(); }

private:
    static constexpr int64_t TIMEOUT_MS = 20 * logic::SECOND;
    static constexpr size_t PATH_SIZE = 384;

    logic::FetchTimer timers_[SOURCE_COUNT];
    char paths_[SOURCE_COUNT][PATH_SIZE] = {};
    Snapshot snapshot_;
    // WHY: one fixed buffer, see AI.md "DON'T use String in code that runs forever"
    char buffer_[6 * 1024];
};
