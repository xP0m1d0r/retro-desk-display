#include "core/fetcher.h"

#include <stdio.h>
#include <string.h>

#include "core/text.h"

using logic::FetchResult;

void Fetcher::step(Connection& connection, const Moment& now, uint32_t random) {
    state::read(snapshot_);
    for (size_t i = 0; i < SOURCE_COUNT; ++i) {
        const Source& source = SOURCES[i];
        char path[PATH_SIZE] = "";
        if (source.wanted(snapshot_.settings) && !source.buildPath(snapshot_.settings, path, sizeof(path))) continue;
        if (strcmp(path, paths_[i]) != 0) {  // switched on or off, or another place
            strcpy(paths_[i], path);
            timers_[i] = logic::FetchTimer();
            state::changeData(source.forget, false);
        }
        if (path[0] == 0 || !timers_[i].due(now.uptimeMs)) continue;

        const char* body = nullptr;
        size_t length = 0;
        FetchResult result = http::get(connection, source.host, path, buffer_, sizeof(buffer_), TIMEOUT_MS, body, length);

        // The request took a while. If the place changed meanwhile, this answer is for the old one.
        state::read(snapshot_);
        char pathNow[PATH_SIZE] = "";
        if (source.wanted(snapshot_.settings)) source.buildPath(snapshot_.settings, pathNow, sizeof(pathNow));
        if (strcmp(path, pathNow) != 0) return;

        if (result == FetchResult::Ok) {
            bool usable = false;
            state::changeData([&](Data& data) { usable = source.accept(body, length, now, data); }, false);
            if (!usable) result = FetchResult::BadData;
        }
        timers_[i].finished(connection.nowMs(), result, source.intervalMinutes * logic::MINUTE, random);
        state::changeDiagnostics([&](Diagnostics& d) {
            if (strcmp(source.name, "weather") == 0) text::copy(d.weather, sizeof(d.weather), logic::name(result));
        });
        return;
    }
}
