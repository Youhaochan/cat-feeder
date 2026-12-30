#include "lan_control.h"
#include "feed_schedule.h"
#include "motor_settings.h"
#include "lan_page.h"
#include "pins.h"
#include <Arduino.h>
#include <atomic>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_camera.h>
#include <esp_http_server.h>
#include <esp_system.h>
#include <mbedtls/base64.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#if __has_include("network_config.h")
#include "network_config.h"
#define FEEDER_HAS_NETWORK_CONFIG 1
#else
#define FEEDER_HAS_NETWORK_CONFIG 0
#define FEEDER_WIFI_SSID ""
#define FEEDER_WIFI_PASSWORD ""
#define FEEDER_WEB_PASSWORD ""
#endif
#ifndef FEEDER_ENABLE_CAMERA
#define FEEDER_ENABLE_CAMERA 1
#endif
#ifndef FEEDER_CAMERA_VFLIP
#define FEEDER_CAMERA_VFLIP 1
#endif
#ifndef FEEDER_CAMERA_HMIRROR
#define FEEDER_CAMERA_HMIRROR 0
#endif
#ifndef FEEDER_HOSTNAME
#define FEEDER_HOSTNAME "catfeeder"
#endif

namespace {
QueueHandle_t commands = nullptr;
portMUX_TYPE statusMux = portMUX_INITIALIZER_UNLOCKED;
LanControl::Status currentStatus{};
LanControl::StopRequest stopRequested = LanControl::StopRequest::None;
bool enabled = false;
const char* disabledReason = "LAN has not started";
std::atomic<bool> cameraReady{false};
std::atomic<uint16_t> lastDisconnectReason{0};
std::atomic<uint32_t> linkGeneration{0};
bool wasConnected = false;
bool clockStarted = false;
bool connectionReported = false;
bool mdnsStarted = false;
bool mdnsReady = false;
const char* deviceHostname = FEEDER_HOSTNAME;
httpd_handle_t webServer = nullptr;
httpd_handle_t imageServer = nullptr;
char expectedAuthorization[160] = {};
char imageToken[33] = {};
// Single HTTP control task owns this replay cache; no cross-task mutation.
char recentIds[16][49] = {};
uint8_t nextId = 0;
uint32_t lastServerAttempt = 0;
uint32_t lastConnectionReport = 0;
uint32_t lastNameAttempt = 0;

bool validHostname(const char* name) {
    const size_t n = strlen(name);
    if (!n || n > 63 || name[0] == '-' || name[n-1] == '-') return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}

void printPhoneUrls() {
    if (mdnsReady) Serial.printf("Phone (fixed name): http://%s.local/\n", deviceHostname);
    Serial.print("Phone: http://"); Serial.print(WiFi.localIP()); Serial.println("/");
    Serial.println("Web login: feeder / your configured web password (password not printed)");
}

void startLocalName() {
    // Called while stopped, including after reconnection. Name discovery is
    // optional: failure must not disable numeric-IP access or motor control.
    lastNameAttempt = millis();
    if (mdnsStarted) { MDNS.end(); mdnsStarted = false; }
    mdnsReady = false;
    if (!MDNS.begin(deviceHostname)) {
        Serial.println("mDNS startup failed; numeric IP still works. Will retry while motor is stopped.");
        return;
    }
    mdnsStarted = true;
    mdnsReady = true;
    if (!MDNS.addService("http", "tcp", 80))
        Serial.println("HTTP service discovery registration failed; hostname lookup is still enabled.");
    connectionReported = false;
}

const char* wifiStatusName(wl_status_t status) {
    switch (status) {
    case WL_IDLE_STATUS: return "CONNECTING";
    case WL_NO_SSID_AVAIL: return "NO_SSID_AVAILABLE";
    case WL_SCAN_COMPLETED: return "SCAN_COMPLETED";
    case WL_CONNECTED: return "CONNECTED";
    case WL_CONNECT_FAILED: return "CONNECT_FAILED";
    case WL_CONNECTION_LOST: return "CONNECTION_LOST";
    case WL_DISCONNECTED: return "DISCONNECTED";
    default: return "UNKNOWN";
    }
}

const char* disconnectHint(uint16_t reason) {
    switch (reason) {
    case WIFI_REASON_NO_AP_FOUND: return "AP not found: check Wi-Fi name, 2.4GHz band and signal";
    case WIFI_REASON_AUTH_FAIL: return "Authentication failed: check Wi-Fi password and router security";
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT: return "Handshake timeout: check password, signal and router security";
    case WIFI_REASON_ASSOC_FAIL: return "Router association failed: check signal and router access restrictions";
    default: return "Check 2.4GHz Wi-Fi, credentials and router connection";
    }
}

LanControl::Status snapshot() {
    portENTER_CRITICAL(&statusMux);
    const auto value = currentStatus;
    portEXIT_CRITICAL(&statusMux);
    return value;
}

esp_err_t json(httpd_req_t* req, const char* status, const char* body) {
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    return httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
}

bool equalSecret(const char* a, const char* b) {
    const size_t n = strlen(a);
    if (n != strlen(b)) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < n; ++i) diff |= a[i] ^ b[i];
    return diff == 0;
}

bool authorize(httpd_req_t* req) {
    char supplied[sizeof(expectedAuthorization)] = {};
    const size_t n = httpd_req_get_hdr_value_len(req, "Authorization");
    if (n && n < sizeof(supplied) &&
        httpd_req_get_hdr_value_str(req, "Authorization", supplied, sizeof(supplied)) == ESP_OK &&
        equalSecret(supplied, expectedAuthorization)) return true;
    httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"CatFeeder\"");
    json(req, "401 Unauthorized", "{\"error\":\"Login required\"}");
    return false;
}

bool authorizeControl(httpd_req_t* req) {
    if (!authorize(req)) return false;
    // A cross-origin HTML form cannot supply this header. No CORS allowance.
    char header[4] = {};
    if (httpd_req_get_hdr_value_str(req, "X-Feeder-Control", header, sizeof(header)) != ESP_OK || strcmp(header, "1")) {
        json(req, "403 Forbidden", "{\"error\":\"Control header required\"}");
        return false;
    }
    return true;
}

esp_err_t rootHandler(httpd_req_t* req) {
    if (!authorize(req)) return ESP_OK;
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Referrer-Policy", "no-referrer");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    return httpd_resp_send(req, kLanPage, sizeof(kLanPage)-1);
}

const char* sourceName(FeedSource source) {
    switch (source) {
    case FeedSource::Button: return "button";
    case FeedSource::Serial: return "serial";
    case FeedSource::Web: return "web";
    case FeedSource::Scheduled: return "scheduled";
    default: return "unknown";
    }
}

const char* outcomeName(FeedOutcome outcome) {
    switch (outcome) {
    case FeedOutcome::Completed: return "completed";
    case FeedOutcome::Stalled: return "stalled";
    case FeedOutcome::Timeout: return "timeout";
    case FeedOutcome::EncoderFault: return "encoder_fault";
    case FeedOutcome::MotorFault: return "motor_fault";
    default: return "stopped";
    }
}

esp_err_t statusHandler(httpd_req_t* req) {
    if (!authorize(req)) return ESP_OK;
    const auto s = snapshot();
    char body[3800];
    size_t length = snprintf(body, sizeof(body),
        "{\"motor_ready\":%s,\"encoder_ready\":%s,\"running\":%s,\"recovering\":%s,\"button_held\":%s,\"timed_run\":false,"
        "\"duty\":%u,\"remaining_ms\":%lu,\"uptime_ms\":%lu,\"camera_ready\":%s,\"last_result\":\"%s\",\"direction\":\"%s\","
        "\"feed_turns\":%u,\"feed_turn_limit\":%u,\"counts_per_turn\":%lu,\"feed_counts\":%lu,\"reversals\":%u,\"stalls\":%u,\"stall_count\":%lu,"
        "\"clock_ready\":%s,\"storage_ready\":%s,\"history_saved\":%s,"
        "\"schedule_enabled\":%s,\"schedule_minute\":%u,\"feed_count\":%lu,\"schedule_limit\":%u,\"schedule_minutes\":[",
        s.motorReady ? "true" : "false", s.encoderReady ? "true" : "false", s.running ? "true" : "false",
        s.recovering ? "true" : "false", s.buttonHeld ? "true" : "false",
        static_cast<unsigned>(s.duty), static_cast<unsigned long>(s.remainingMs),
        static_cast<unsigned long>(s.uptimeMs), cameraReady ? "true" : "false", s.lastResult ? s.lastResult : "idle",
        s.forward ? "forward" : "reverse", static_cast<unsigned>(s.feedTurns), static_cast<unsigned>(FeedSession::kMaxTurns),
        static_cast<unsigned long>(FeedSession::kCountsPerTurn), static_cast<unsigned long>(s.feedCounts),
        static_cast<unsigned>(s.reversals), static_cast<unsigned>(s.stalls), static_cast<unsigned long>(s.history.totalStalls),
        s.clockReady ? "true" : "false", s.storageReady ? "true" : "false", s.historySaved ? "true" : "false",
        s.schedule.enabled ? "true" : "false",
        static_cast<unsigned>(s.schedule.count ? s.schedule.minutes[0] : FeedSchedule::kDefaultMinute),
        static_cast<unsigned long>(s.history.total), static_cast<unsigned>(FeedSchedule::kMaxTimes));
    for (uint8_t i = 0; i < s.schedule.count; ++i) {
        length += snprintf(body + length, sizeof(body) - length, "%s%u", i ? "," : "",
                           static_cast<unsigned>(s.schedule.minutes[i]));
    }
    length += snprintf(body + length, sizeof(body) - length, "],\"history\":[");
    for (uint8_t i = 0; i < s.history.size() && length < sizeof(body); ++i) {
        const auto& record = s.history.newest(i);
        char counts[12] = "null";
        char stalls[5] = "null";
        if (record.counts != FeedRecord::kUnknownCounts)
            snprintf(counts, sizeof(counts), "%lu", static_cast<unsigned long>(record.counts));
        if (record.stalls != FeedRecord::kUnknownStalls)
            snprintf(stalls, sizeof(stalls), "%u", static_cast<unsigned>(record.stalls));
        length += snprintf(body + length, sizeof(body) - length,
            "%s{\"time\":%lu,\"duration_ms\":%lu,\"source\":\"%s\",\"completed\":%s,\"outcome\":\"%s\",\"counts\":%s,\"reversals\":%u,\"stalls\":%s}", i ? "," : "",
            static_cast<unsigned long>(record.time), static_cast<unsigned long>(record.durationMs),
            sourceName(record.source), record.outcome == FeedOutcome::Completed ? "true" : "false",
            outcomeName(record.outcome), counts, static_cast<unsigned>(record.reversals), stalls);
    }
    if (length + 3 > sizeof(body))
        return json(req, "500 Internal Server Error", "{\"error\":\"Status response too large\"}");
    strcpy(body + length, "]}");
    return json(req, "200 OK", body);
}

bool readForm(httpd_req_t* req, char* body, size_t capacity) {
    char type[80] = {};
    if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
        strcmp(type, "application/x-www-form-urlencoded") != 0) {
        json(req, "415 Unsupported Media Type", "{\"error\":\"Use URL-encoded form\"}");
        return false;
    }
    if (!req->content_len || req->content_len >= capacity) {
        json(req, "400 Bad Request", "{\"error\":\"Invalid body length\"}");
        return false;
    }
    size_t read = 0;
    while (read < req->content_len) {
        const int n = httpd_req_recv(req, body+read, req->content_len-read);
        if (n <= 0) {
            json(req, "408 Request Timeout", "{\"error\":\"Request body timeout\"}");
            return false;
        }
        read += n;
    }
    body[read] = '\0';
    return true;
}

esp_err_t feedHandler(httpd_req_t* req) {
    if (!authorizeControl(req)) return ESP_OK;
    const uint32_t generation = linkGeneration.load();
    char body[160], id[49], obsolete[16];
    if (!readForm(req, body, sizeof(body))) return ESP_OK;
    if (httpd_query_key_value(body, "request_id", id, sizeof(id)) != ESP_OK || !id[0])
        return json(req, "400 Bad Request", "{\"error\":\"request_id required\"}");
    if (httpd_query_key_value(body, "duration_ms", obsolete, sizeof(obsolete)) != ESP_ERR_NOT_FOUND ||
        httpd_query_key_value(body, "direction", obsolete, sizeof(obsolete)) != ESP_ERR_NOT_FOUND)
        return json(req, "400 Bad Request", "{\"error\":\"Feeding uses saved turns and automatic direction\"}");
    for (const char* p = id; *p; ++p)
        if (!isalnum(static_cast<unsigned char>(*p)) && *p != '-' && *p != '_')
            return json(req, "400 Bad Request", "{\"error\":\"Invalid request_id\"}");
    for (const auto& old : recentIds)
        if (!strcmp(old, id)) return json(req, "200 OK", "{\"duplicate\":true}");
    const auto s = snapshot();
    if (!s.motorReady) return json(req, "503 Service Unavailable", "{\"error\":\"Motor unavailable\"}");
    if (!s.encoderReady) return json(req, "503 Service Unavailable", "{\"error\":\"Encoder unavailable\"}");
    if (s.running || s.buttonHeld) return json(req, "409 Conflict", "{\"error\":\"Motor busy or button held\"}");
    if (WiFi.status() != WL_CONNECTED || generation != linkGeneration.load())
        return json(req, "503 Service Unavailable", "{\"error\":\"Wi-Fi connection changed\"}");
    const LanControl::Command cmd{LanControl::CommandType::Feed, 0, millis(), generation, {}};
    if (xQueueSend(commands, &cmd, 0) != pdTRUE)
        return json(req, "503 Service Unavailable", "{\"error\":\"A command is already pending\"}");
    strlcpy(recentIds[nextId], id, sizeof(recentIds[nextId]));
    nextId = (nextId+1) % 16;
    // Accepted into queue, not a promise that the motor has already started.
    return json(req, "202 Accepted", "{\"queued\":true}");
}

esp_err_t dutyHandler(httpd_req_t* req) {
    if (!authorizeControl(req)) return ESP_OK;
    const uint32_t generation = linkGeneration.load();
    char body[64], value[16];
    if (!readForm(req, body, sizeof(body))) return ESP_OK;
    uint8_t duty;
    if (httpd_query_key_value(body, "duty", value, sizeof(value)) != ESP_OK ||
        !MotorSettings::parseDuty(value, duty))
        return json(req, "400 Bad Request", "{\"error\":\"Duty must be an integer from 32 to 255\"}");
    if (!snapshot().motorReady)
        return json(req, "503 Service Unavailable", "{\"error\":\"Motor unavailable\"}");
    if (WiFi.status() != WL_CONNECTED || generation != linkGeneration.load())
        return json(req, "503 Service Unavailable", "{\"error\":\"Wi-Fi connection changed\"}");
    const LanControl::Command cmd{LanControl::CommandType::SetDuty, duty, millis(), generation, {}};
    if (xQueueSend(commands, &cmd, 0) != pdTRUE)
        return json(req, "503 Service Unavailable", "{\"error\":\"A command is already pending\"}");
    return json(req, "202 Accepted", "{\"queued\":true}");
}

esp_err_t scheduleHandler(httpd_req_t* req) {
    if (!authorizeControl(req)) return ESP_OK;
    const uint32_t generation = linkGeneration.load();
    char body[96], minutes[FeedSchedule::kMaxTimes * 5], enabledValue[2];
    if (!readForm(req, body, sizeof(body))) return ESP_OK;
    if (httpd_query_key_value(body, "enabled", enabledValue, sizeof(enabledValue)) != ESP_OK ||
        (strcmp(enabledValue, "0") && strcmp(enabledValue, "1")))
        return json(req, "400 Bad Request", "{\"error\":\"enabled must be 0 or 1\"}");
    auto minutesResult = httpd_query_key_value(body, "minutes", minutes, sizeof(minutes));
    const bool legacy = minutesResult == ESP_ERR_NOT_FOUND;
    if (legacy) minutesResult = httpd_query_key_value(body, "minute", minutes, 5);
    FeedSchedule::Settings settings;
    settings.enabled = enabledValue[0] == '1';
    if (minutesResult != ESP_OK || !FeedSchedule::parseMinutes(minutes, settings) ||
        !settings.valid() || (legacy && settings.count != 1))
        return json(req, "400 Bad Request", "{\"error\":\"Invalid, duplicate or too many schedule times\"}");
    const auto s = snapshot();
    if (!s.storageReady) return json(req, "503 Service Unavailable", "{\"error\":\"Storage unavailable\"}");
    if (s.running || s.buttonHeld) return json(req, "409 Conflict", "{\"error\":\"Motor busy or button held\"}");
    if (legacy && s.schedule.count > 1)
        return json(req, "409 Conflict", "{\"error\":\"Use minutes to edit a multi-time schedule\"}");
    if (WiFi.status() != WL_CONNECTED || generation != linkGeneration.load())
        return json(req, "503 Service Unavailable", "{\"error\":\"Wi-Fi connection changed\"}");
    const LanControl::Command cmd{LanControl::CommandType::SetSchedule, legacy, millis(), generation, settings};
    if (xQueueSend(commands, &cmd, 0) != pdTRUE)
        return json(req, "503 Service Unavailable", "{\"error\":\"A command is already pending\"}");
    return json(req, "202 Accepted", "{\"queued\":true}");
}

esp_err_t turnsHandler(httpd_req_t* req) {
    if (!authorizeControl(req)) return ESP_OK;
    const uint32_t generation = linkGeneration.load();
    char body[32], turns[4];
    if (!readForm(req, body, sizeof(body))) return ESP_OK;
    if (httpd_query_key_value(body, "turns", turns, sizeof(turns)) != ESP_OK || !turns[0] ||
        turns[strspn(turns, "0123456789")])
        return json(req, "400 Bad Request", "{\"error\":\"Enter an integer number of turns\"}");
    const uint32_t value = strtoul(turns, nullptr, 10);
    if (!FeedSession::validTurns(value))
        return json(req, "400 Bad Request", "{\"error\":\"Turns must be 1..10\"}");
    const auto s = snapshot();
    if (!s.storageReady) return json(req, "503 Service Unavailable", "{\"error\":\"Storage unavailable\"}");
    if (s.running || s.buttonHeld) return json(req, "409 Conflict", "{\"error\":\"Motor busy or button held\"}");
    if (WiFi.status() != WL_CONNECTED || generation != linkGeneration.load())
        return json(req, "503 Service Unavailable", "{\"error\":\"Wi-Fi connection changed\"}");
    const LanControl::Command cmd{LanControl::CommandType::SetTurns, value, millis(), generation, {}};
    if (xQueueSend(commands, &cmd, 0) != pdTRUE)
        return json(req, "503 Service Unavailable", "{\"error\":\"A command is already pending\"}");
    return json(req, "202 Accepted", "{\"queued\":true}");
}

esp_err_t stopHandler(httpd_req_t* req) {
    if (!authorizeControl(req)) return ESP_OK;
    portENTER_CRITICAL(&statusMux);
    stopRequested = LanControl::StopRequest::User;
    portEXIT_CRITICAL(&statusMux);
    return json(req, "202 Accepted", "{\"stop_requested\":true}");
}

esp_err_t tokenHandler(httpd_req_t* req) {
    if (!authorize(req)) return ESP_OK;
    if (!cameraReady) return json(req, "503 Service Unavailable", "{\"error\":\"Camera unavailable\"}");
    char body[96];
    snprintf(body, sizeof(body), "{\"token\":\"%s\",\"port\":81}", imageToken);
    return json(req, "200 OK", body);
}

esp_err_t captureHandler(httpd_req_t* req) {
    char query[128] = {}, token[40] = {};
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK ||
        httpd_query_key_value(query, "token", token, sizeof(token)) != ESP_OK ||
        !equalSecret(token, imageToken))
        return json(req, "401 Unauthorized", "{\"error\":\"Image token required\"}");
    if (!cameraReady) return json(req, "503 Service Unavailable", "{\"error\":\"Camera unavailable\"}");
    camera_fb_t* frame = esp_camera_fb_get();
    if (!frame) return json(req, "503 Service Unavailable", "{\"error\":\"Capture failed\"}");
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    const auto result = httpd_resp_send(req, reinterpret_cast<const char*>(frame->buf), frame->len);
    esp_camera_fb_return(frame);
    return result;
}

bool initCamera() {
    if (!FEEDER_ENABLE_CAMERA) return false;
    camera_config_t config{};
    // Motor uses channels 2 and 3 / timer 1; camera gets channel 0 / timer 0.
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer = LEDC_TIMER_0;
    config.pin_d0 = CAM_D0; config.pin_d1 = CAM_D1;
    config.pin_d2 = CAM_D2; config.pin_d3 = CAM_D3;
    config.pin_d4 = CAM_D4; config.pin_d5 = CAM_D5;
    config.pin_d6 = CAM_D6; config.pin_d7 = CAM_D7;
    config.pin_xclk = CAM_XCLK; config.pin_pclk = CAM_PCLK;
    config.pin_vsync = CAM_VSYNC; config.pin_href = CAM_HREF;
    config.pin_sccb_sda = CAM_SIOD; config.pin_sccb_scl = CAM_SIOC;
    config.pin_pwdn = CAM_PWDN; config.pin_reset = CAM_RESET;
    config.xclk_freq_hz = 20000000;
    config.pixel_format = PIXFORMAT_JPEG;
    config.frame_size = FRAMESIZE_QVGA; // Start at 320x240 to limit traffic.
    config.jpeg_quality = 12;
    config.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
    config.fb_count = psramFound() ? 2 : 1;
    config.grab_mode = psramFound() ? CAMERA_GRAB_LATEST : CAMERA_GRAB_WHEN_EMPTY;
    const esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("Camera init failed: 0x%x; motor/web control remains available.\n", static_cast<unsigned>(err));
        return false;
    }
    sensor_t* sensor = esp_camera_sensor_get();
    if (sensor) {
        sensor->set_vflip(sensor, FEEDER_CAMERA_VFLIP);
        sensor->set_hmirror(sensor, FEEDER_CAMERA_HMIRROR);
    }
    Serial.println("Camera ready: JPEG 320x240.");
    return true;
}

bool addRoute(httpd_handle_t server, const char* uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t*)) {
    httpd_uri_t route{};
    route.uri = uri; route.method = method; route.handler = handler;
    return httpd_register_uri_handler(server, &route) == ESP_OK;
}

bool startServers() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_open_sockets = 3;
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 1;
    config.send_wait_timeout = 1;
    if (httpd_start(&webServer, &config) != ESP_OK) return false;
    if (!addRoute(webServer, "/", HTTP_GET, rootHandler) ||
        !addRoute(webServer, "/api/status", HTTP_GET, statusHandler) ||
        !addRoute(webServer, "/api/feed", HTTP_POST, feedHandler) ||
        !addRoute(webServer, "/api/duty", HTTP_POST, dutyHandler) ||
        !addRoute(webServer, "/api/schedule", HTTP_POST, scheduleHandler) ||
        !addRoute(webServer, "/api/turns", HTTP_POST, turnsHandler) ||
        !addRoute(webServer, "/api/stop", HTTP_POST, stopHandler) ||
        !addRoute(webServer, "/api/camera-token", HTTP_GET, tokenHandler)) {
        httpd_stop(webServer); webServer = nullptr;
        return false;
    }
    if (cameraReady) {
        config.server_port = 81;
        config.ctrl_port += 1;
        config.stack_size = 4096;
        if (httpd_start(&imageServer, &config) != ESP_OK) {
            Serial.println("Image server unavailable; motor control remains available.");
            cameraReady = false;
        } else if (!addRoute(imageServer, "/capture", HTTP_GET, captureHandler)) {
            httpd_stop(imageServer); imageServer = nullptr;
            cameraReady = false;
        }
    }
    return true;
}
}

void LanControl::begin() {
    if (!FEEDER_HAS_NETWORK_CONFIG) {
        disabledReason = "Missing include/network_config.h; copy and fill network_config.example.h, then upload again";
        printStatus();
        return;
    }
    const size_t passwordLength = strlen(FEEDER_WEB_PASSWORD);
    if (!strlen(FEEDER_WIFI_SSID) || !strcmp(FEEDER_WIFI_SSID, "YOUR_2_4G_WIFI") ||
        passwordLength < 8 || passwordLength > 64 || !strcmp(FEEDER_WEB_PASSWORD, "CHANGE_ME_BEFORE_USE")) {
        disabledReason = "Wi-Fi name or web password is empty, invalid or still a placeholder; edit network_config.h and upload again";
        printStatus();
        return;
    }
    for (const unsigned char c : String(FEEDER_WEB_PASSWORD)) {
        if (c < 32 || c > 126) {
            disabledReason = "Web password must use 8..64 printable ASCII characters";
            printStatus();
            return;
        }
    }
    commands = xQueueCreate(1, sizeof(Command));
    if (!commands) { disabledReason = "LAN command queue allocation failed"; printStatus(); return; }
    const String credentials = String("feeder:")+FEEDER_WEB_PASSWORD;
    size_t encodedLength = 0;
    strcpy(expectedAuthorization, "Basic ");
    if (mbedtls_base64_encode(reinterpret_cast<unsigned char*>(expectedAuthorization)+6,
            sizeof(expectedAuthorization)-7, &encodedLength,
            reinterpret_cast<const unsigned char*>(credentials.c_str()), credentials.length()) != 0) {
        disabledReason = "LAN credential encoding failed"; printStatus(); return;
    }
    expectedAuthorization[6+encodedLength] = '\0';
    uint8_t randomBytes[16];
    esp_fill_random(randomBytes, sizeof(randomBytes));
    for (size_t i = 0; i < sizeof(randomBytes); ++i) snprintf(imageToken+2*i, 3, "%02x", randomBytes[i]);
    cameraReady = initCamera();
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
        if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
            lastDisconnectReason.store(info.wifi_sta_disconnected.reason);
        else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP)
            lastDisconnectReason.store(0);
    });
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    if (!validHostname(deviceHostname)) {
        deviceHostname = "catfeeder";
        Serial.println("Invalid FEEDER_HOSTNAME; using catfeeder instead (omit .local in configuration).");
    }
    WiFi.setHostname(deviceHostname);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
    WiFi.begin(FEEDER_WIFI_SSID, FEEDER_WIFI_PASSWORD);
    enabled = true;
    lastConnectionReport = millis();
    Serial.println("Connecting to Wi-Fi without blocking physical button control...");
    Serial.println("Enter w to query Wi-Fi status / URL; connection diagnostics repeat every 10 seconds while offline.");
}

void LanControl::printStatus() {
    if (!enabled) {
        Serial.print("LAN: DISABLED - ");
        Serial.println(disabledReason);
        return;
    }
    const wl_status_t status = WiFi.status();
    Serial.printf("Wi-Fi: %s (status=%d)\n", wifiStatusName(status), static_cast<int>(status));
    if (status != WL_CONNECTED) {
        const uint16_t reason = lastDisconnectReason.load();
        if (reason) Serial.printf("Last disconnect reason=%u: %s\n", static_cast<unsigned>(reason), disconnectHint(reason));
        else Serial.println("Still connecting. ESP32 requires 2.4GHz Wi-Fi. No phone URL until connected.");
        return;
    }
    if (webServer) {
        printPhoneUrls();
    } else {
        Serial.println("Wi-Fi connected; web server is not ready. Stop the motor and wait for server startup.");
    }
    Serial.printf("Wi-Fi signal: %d dBm; camera: %s\n", WiFi.RSSI(), cameraReady ? "ready" : "not ready / disabled");
    Serial.print("Router DHCP reservation MAC: "); Serial.println(WiFi.macAddress());
}

void LanControl::update(const Status& status) {
    portENTER_CRITICAL(&statusMux);
    currentStatus = status;
    portEXIT_CRITICAL(&statusMux);
    if (!enabled) return;
    const bool connected = WiFi.status() == WL_CONNECTED;
    if (connected != wasConnected) {
        linkGeneration.fetch_add(1);
        xQueueReset(commands);
        mdnsReady = false;
        lastNameAttempt = 0;
    }
    if (wasConnected && !connected) {
        portENTER_CRITICAL(&statusMux);
        if (stopRequested == StopRequest::None) stopRequested = StopRequest::Disconnected;
        portEXIT_CRITICAL(&statusMux);
        connectionReported = false;
        Serial.println("Wi-Fi disconnected; LAN commands cancelled.");
    }
    wasConnected = connected;
    if (!connected) {
        if (static_cast<uint32_t>(millis()-lastConnectionReport) >= 10000) {
            lastConnectionReport = millis();
            printStatus();
        }
        return;
    }
    if (!clockStarted && !status.running) {
        configTime(0, 0, "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
        clockStarted = true;
    }
    if (!webServer && !status.running && (!lastServerAttempt || millis()-lastServerAttempt >= 5000)) {
        lastServerAttempt = millis();
        if (!startServers()) Serial.println("Web server start failed; will retry.");
    }
    if (webServer && !status.running && !mdnsReady &&
        (!lastNameAttempt || static_cast<uint32_t>(millis()-lastNameAttempt) >= 10000)) {
        startLocalName();
    }
    if (webServer && !connectionReported) {
        printPhoneUrls();
        connectionReported = true;
    }
}

bool LanControl::takeCommand(Command& command) {
    if (!commands || WiFi.status() != WL_CONNECTED) return false;
    if (xQueueReceive(commands, &command, 0) != pdTRUE) return false;
    // Reconnection must never replay an old feeding request.
    return command.connectionGeneration == linkGeneration.load() &&
           static_cast<uint32_t>(millis()-command.receivedAt) <= 2000;
}

LanControl::StopRequest LanControl::takeStopRequest() {
    portENTER_CRITICAL(&statusMux);
    const auto value = stopRequested;
    stopRequested = StopRequest::None;
    portEXIT_CRITICAL(&statusMux);
    if (value != StopRequest::None && commands) xQueueReset(commands);
    return value;
}

void LanControl::cancelPending() {
    if (commands) xQueueReset(commands);
}
