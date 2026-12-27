#include "net/web.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_timer.h>

#include "core/message.h"
#include "core/state.h"
#include "core/text.h"
#include "core/timezones.h"
#include "core/web_guard.h"
#include "device_info.h"
#include "net/storage.h"
#include "net/time_sync.h"
#include "net/wifi_task.h"

extern const char pageStart[] asm("_binary_web_index_html_start");

namespace {

// The server handles one request after the other, so these can be shared by all handlers.
Snapshot snapshot;
char body[2048];
char answer[3072];

using Handler = esp_err_t (*)(httpd_req_t*, JsonObjectConst);

struct Route {
    const char* path;
    httpd_method_t method;
    Handler handler;
};

// ---- Answers ------------------------------------------------------------------------------

esp_err_t sendJson(httpd_req_t* request, const JsonDocument& doc, const char* status = "200 OK") {
    if (doc.overflowed() || measureJson(doc) >= sizeof(answer)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
    }
    const size_t length = serializeJson(doc, answer, sizeof(answer));
    httpd_resp_set_status(request, status);
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, answer, static_cast<ssize_t>(length));
}

esp_err_t sendOk(httpd_req_t* request) {
    JsonDocument doc;
    doc["ok"] = true;
    return sendJson(request, doc);
}

esp_err_t sendProblem(httpd_req_t* request, const char* status, const char* why) {
    JsonDocument doc;
    doc["error"] = why;
    return sendJson(request, doc, status);
}

// ---- Handlers -----------------------------------------------------------------------------

esp_err_t getPage(httpd_req_t* request, JsonObjectConst) {
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-cache");
    httpd_resp_set_hdr(request, "X-Content-Type-Options", "nosniff");
    // The page may talk to this device and to the place search, nothing else.
    httpd_resp_set_hdr(request, "Content-Security-Policy",
                       "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; "
                       "connect-src 'self' https://geocoding-api.open-meteo.com; img-src data:; "
                       "form-action 'none'; base-uri 'none'; frame-ancestors 'none'");
    return httpd_resp_send(request, pageStart, HTTPD_RESP_USE_STRLEN);
}

esp_err_t getSettings(httpd_req_t* request, JsonObjectConst) {
    state::read(snapshot);
    JsonDocument doc;
    settings::toJson(snapshot.settings, doc.to<JsonObject>(), settings::Secrets::Hide);
    return sendJson(request, doc);
}

esp_err_t postSettings(httpd_req_t* request, JsonObjectConst in) {
    char error[96];
    if (!storage::change(in, error, sizeof(error))) return sendProblem(request, "400 Bad Request", error);
    return sendOk(request);
}

esp_err_t getMessage(httpd_req_t* request, JsonObjectConst) {
    state::read(snapshot);
    JsonDocument doc;
    doc["text"] = snapshot.data.message.text;
    return sendJson(request, doc);
}

esp_err_t postMessage(httpd_req_t* request, JsonObjectConst in) {
    const JsonString text = in["text"];
    if (text.isNull()) return sendProblem(request, "400 Bad Request", "text is missing");
    if (strlen(text.c_str()) != text.size()) return sendProblem(request, "400 Bad Request", "text contains a zero byte");
    static Message message;
    if (const char* why = message::set(text.c_str(), message)) return sendProblem(request, "400 Bad Request", why);
    message.receivedUptimeMs = esp_timer_get_time() / 1000;
    message.receivedUtc = time_sync::utc();
    // WHY: memory only, see AI.md "DON'T write to flash often"
    state::changeData([&](Data& data) { data.message = message; }, true);
    return sendOk(request);
}

esp_err_t getStatus(httpd_req_t* request, JsonObjectConst) {
    state::read(snapshot);
    const Diagnostics d = state::diagnostics();
    JsonDocument doc;
    doc["version"] = device_info::VERSION;
    doc["uptime_seconds"] = esp_timer_get_time() / 1000000;
    doc["ip"] = snapshot.net.ip;
    doc["wifi_dbm"] = snapshot.net.connected ? d.wifiDbm : 0;
    doc["setup_open"] = snapshot.net.setupOpen;
    doc["time_known"] = time_sync::known();
    doc["weather"] = d.weather;
    doc["display"] = d.displayWorks ? "ok" : "BUSY timeout, check the plugs";
    doc["free_memory"] = ESP.getFreeHeap();
    doc["largest_block"] = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    doc["last_restart"] = device_info::lastRestart();
    doc["crashes"] = device_info::crashes();
    doc["safe_mode"] = snapshot.safeMode;
    return sendJson(request, doc);
}

esp_err_t getNetworks(httpd_req_t* request, JsonObjectConst) {
    static wifi::Network list[wifi::MAX_NETWORKS];
    bool scanning = false;
    const size_t count = wifi::networks(list, scanning);
    JsonDocument doc;
    doc["scanning"] = scanning;
    JsonArray names = doc["networks"].to<JsonArray>();
    for (size_t i = 0; i < count; ++i) {
        JsonObject item = names.add<JsonObject>();
        item["name"] = list[i].name;
        item["dbm"] = list[i].dbm;
        item["open"] = list[i].open;
    }
    return sendJson(request, doc);
}

esp_err_t postNetworks(httpd_req_t* request, JsonObjectConst) {
    wifi::requestScan();
    return sendOk(request);
}

esp_err_t getTimezones(httpd_req_t* request, JsonObjectConst) {
    // About 9 KB, so it goes out in pieces instead of filling the memory.
    httpd_resp_set_type(request, "application/json");
    answer[0] = 0;
    size_t used = 0;
    for (size_t i = 0; i < TIMEZONE_COUNT; ++i) {
        used += snprintf(answer + used, sizeof(answer) - used, "%s\"%s\"", i == 0 ? "[" : ",", TIMEZONES[i].name);
        if (used > sizeof(answer) - 64) {
            if (httpd_resp_send_chunk(request, answer, static_cast<ssize_t>(used)) != ESP_OK) return ESP_FAIL;
            used = 0;
        }
    }
    answer[used++] = ']';
    if (httpd_resp_send_chunk(request, answer, static_cast<ssize_t>(used)) != ESP_OK) return ESP_FAIL;
    return httpd_resp_send_chunk(request, nullptr, 0);
}

esp_err_t postRestart(httpd_req_t* request, JsonObjectConst) {
    const esp_err_t result = sendOk(request);
    state::requestRestart(state::Restart::Plain, "restart from the settings page");
    return result;
}

esp_err_t postFactoryReset(httpd_req_t* request, JsonObjectConst) {
    const esp_err_t result = sendOk(request);
    state::requestRestart(state::Restart::FactoryReset, "factory reset from the settings page");
    return result;
}

const Route ROUTES[] = {
    {"/", HTTP_GET, getPage},
    {"/api/settings", HTTP_GET, getSettings},
    {"/api/settings", HTTP_POST, postSettings},
    {"/api/message", HTTP_GET, getMessage},
    {"/api/message", HTTP_POST, postMessage},
    {"/api/status", HTTP_GET, getStatus},
    {"/api/networks", HTTP_GET, getNetworks},
    {"/api/networks", HTTP_POST, postNetworks},
    {"/api/timezones", HTTP_GET, getTimezones},
    {"/api/restart", HTTP_POST, postRestart},
    {"/api/factory-reset", HTTP_POST, postFactoryReset},
};
constexpr size_t ROUTE_COUNT = sizeof(ROUTES) / sizeof(ROUTES[0]);

// ---- Checks before every handler -------------------------------------------------------------

// Returns the header, or nullptr when it is missing. A header that is too long counts as "":
// that never passes a check.
const char* header(httpd_req_t* request, const char* name, char* out, size_t size) {
    const size_t length = httpd_req_get_hdr_value_len(request, name);
    if (length == 0) return nullptr;
    if (length >= size || httpd_req_get_hdr_value_str(request, name, out, size) != ESP_OK) out[0] = 0;
    return out;
}

esp_err_t toSetupPage(httpd_req_t* request) {
    httpd_resp_set_status(request, "302 Found");
    httpd_resp_set_hdr(request, "Location", "http://192.168.4.1/");
    return httpd_resp_send(request, nullptr, 0);
}

bool readBody(httpd_req_t* request, JsonDocument& doc) {
    if (request->content_len == 0 || request->content_len >= sizeof(body)) return false;
    size_t used = 0;
    int patience = 3;  // each time the socket waits up to 5 seconds
    while (used < request->content_len) {
        const int count = httpd_req_recv(request, body + used, request->content_len - used);
        if (count == HTTPD_SOCK_ERR_TIMEOUT && --patience > 0) continue;
        if (count <= 0) return false;
        used += static_cast<size_t>(count);
    }
    return deserializeJson(doc, body, used, DeserializationOption::NestingLimit(4)) == DeserializationError::Ok &&
           doc.is<JsonObject>();
}

esp_err_t handle(httpd_req_t* request) {
    const Route& route = *static_cast<const Route*>(request->user_ctx);
    char host[80], origin[96], type[64], login[200];

    // WHY: every request passes here first, see AI.md "DON'T loosen the checks on web requests"
    const char* hostHeader = header(request, "Host", host, sizeof(host));
    if (!hostHeader || !web_guard::hostAllowed(hostHeader)) {
        state::read(snapshot);
        if (snapshot.net.setupOpen) return toSetupPage(request);
        return sendProblem(request, "403 Forbidden", "open this page as http://retro-display.local or by its IP address");
    }
    state::read(snapshot);
    if (!web_guard::passwordOk(header(request, "Authorization", login, sizeof(login)), snapshot.settings.webPassword)) {
        delay(500);  // slows down guessing
        httpd_resp_set_hdr(request, "WWW-Authenticate", "Basic realm=\"Retro Desk Display\"");
        return sendProblem(request, "401 Unauthorized", "password needed");
    }
    JsonDocument doc;
    if (route.method == HTTP_POST) {
        const char* why = web_guard::writeProblem(hostHeader, header(request, "Origin", origin, sizeof(origin)),
                                                  header(request, "Content-Type", type, sizeof(type)));
        if (why) return sendProblem(request, "403 Forbidden", why);
        if (!readBody(request, doc)) return sendProblem(request, "400 Bad Request", "body is not JSON or longer than 2000 bytes");
    }
    return route.handler(request, doc.as<JsonObjectConst>());
}

esp_err_t handleUnknown(httpd_req_t* request, httpd_err_code_t) {
    // Phones ask for some page on the internet to find a login page. Lead them to ours.
    state::read(snapshot);
    if (snapshot.net.setupOpen) return toSetupPage(request);
    sendProblem(request, "404 Not Found", "not found");
    return ESP_FAIL;
}

}  // namespace

void startWebServer() {
    httpd_handle_t server = nullptr;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 10 * 1024;
    config.task_priority = 1;
    config.max_uri_handlers = ROUTE_COUNT;
    config.max_open_sockets = 5;
    config.lru_purge_enable = true;  // a forgotten browser tab must not block the page
    if (httpd_start(&server, &config) != ESP_OK) {
        Serial.println("web: server did not start");
        return;
    }
    for (const Route& route : ROUTES) {
        httpd_uri_t uri = {};
        uri.uri = route.path;
        uri.method = route.method;
        uri.handler = handle;
        uri.user_ctx = const_cast<Route*>(&route);
        httpd_register_uri_handler(server, &uri);
    }
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, handleUnknown);
}
