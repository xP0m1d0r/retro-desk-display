// Runs the real fetch code against tools/fake_server.py and draws what the user would see.
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <fstream>
#include <thread>

#include "core/fetcher.h"
#include "core/state.h"
#include "core/text.h"
#include "core/timezones.h"
#include "screens/painter.h"
#include "screens/screen.h"

namespace {

// A plain connection to the fake server. Its clock runs 20 times faster than the real one,
// so a timeout of 20 seconds takes one second.
class FakeConnection : public Connection {
public:
    explicit FakeConnection(int port) : port_(port) {}
    ~FakeConnection() override { FakeConnection::close(); }

    bool open(const char*, int64_t) override {
        socket_ = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_port = htons(static_cast<uint16_t>(port_));
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (connect(socket_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) return false;
        const int on = 1;
#ifdef SO_NOSIGPIPE
        setsockopt(socket_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
        (void)on;
        return true;
    }
    bool send(const char* data, size_t size) override {
        return write(socket_, data, size) == static_cast<ssize_t>(size);
    }
    int receive(char* data, size_t size) override {
        pollfd waiting = {socket_, POLLIN, 0};
        if (poll(&waiting, 1, 0) <= 0) return 0;
        const ssize_t count = read(socket_, data, size);
        return count <= 0 ? -1 : static_cast<int>(count);
    }
    void close() override {
        if (socket_ >= 0) ::close(socket_);
        socket_ = -1;
    }
    int64_t nowMs() override {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now() - started_).count() * 20 + 100 * logic::HOUR;
    }
    void pause() override { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }

private:
    int port_;
    int socket_ = -1;
    std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
};

}  // namespace

// Prints: result, "valid" or "empty", temperature, time in ms (of the fast clock)
int runFetch(int port, bool haveOldData, const char* pictureFile) {
    Settings settings;
    settings.hasPlace = true;
    text::copy(settings.placeName, sizeof(settings.placeName), "Lisbon");
    text::copy(settings.wifiName, sizeof(settings.wifiName), "Home");
    state::setSettings(settings);

    FakeConnection connection(port);
    static Fetcher fetcher;
    const int64_t start = connection.nowMs();
    // The first step would forget old values, because the place is new. So they come after it.
    if (haveOldData) {
        FakeConnection nobody(1);
        fetcher.step(nobody, {start, 0}, 0);
        state::changeData([&](Data& d) {
            d.weather.valid = true;
            d.weather.temperature = -7;
            d.weather.receivedUptimeMs = start;
        }, false);
    }
    const int64_t asked = connection.nowMs();
    fetcher.step(connection, {start + (haveOldData ? logic::HOUR : 0), 1799921340}, 0);
    const int64_t took = connection.nowMs() - asked;

    static Snapshot now;
    state::read(now);
    TimeZone zone;
    clock_time::parseZone("UTC0", zone);
    const ScreenData d{now.settings, now.data, now.net, true, clock_time::toLocal(1799921340, zone), zone, start};
    GFXcanvas1 canvas(Painter::WIDTH, Painter::HEIGHT);
    Painter painter(canvas);
    for (size_t i = 0; i < SCREEN_COUNT; ++i) {
        if (strcmp(SCREENS[i].id, "weather") == 0) drawPage(painter, static_cast<int>(i), d);
    }
    std::ofstream file(pictureFile, std::ios::binary);
    file << "P4\n400 300\n";
    file.write(reinterpret_cast<const char*>(canvas.getBuffer()), 15000);

    printf("%s|%s|%.1f|%lld\n", state::diagnostics().weather, now.data.weather.valid ? "valid" : "empty",
           static_cast<double>(now.data.weather.temperature), static_cast<long long>(took));
    return 0;
}
