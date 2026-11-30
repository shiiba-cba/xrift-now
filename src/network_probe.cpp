#include "network_probe.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <atomic>
#include <time.h>

#include "xrift_probe_ca.h"
#ifdef PRESENCE_INSTANCES
#include <Preferences.h>
#include "instances.h"
#endif

namespace network_probe {
namespace {
constexpr char kUrl[] = "https://api.xrift.net/api/public/v1/worlds?limit=1";
constexpr uint32_t kMaxBackoff = 60000;
constexpr uint32_t kProbeInterval = kRefreshIntervalSeconds * 1000U;
constexpr uint32_t kNoUpdate = 0;
constexpr uint32_t kUpdating = 1;
std::atomic<uint32_t> updateDeadline{kNoUpdate};
std::atomic<Status> current{Status::Setup};
char ssid[33] = {};
char password[64] = {};
bool started = false;
#ifdef PRESENCE_INSTANCES
char apiKey[129] = {};
constexpr char kCredentialNamespace[] = "presence-net";
constexpr char kCredentialKey[] = "config-v1";
struct Credentials {
    char ssid[sizeof(network_probe::ssid)];
    char password[sizeof(network_probe::password)];
    char key[sizeof(apiKey)];
};
enum class Request { None, Setup, Forget };
Request request = Request::None;
std::atomic<bool> stopRequested{false};
std::atomic<bool> workerStopped{false};
bool remember = false;

bool validKey(const char* key, size_t length) {
    if (length <= 9 || length >= sizeof(apiKey) || strncmp(key, "xrift_sk_", 9) != 0) {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        if (key[i] < '!' || key[i] > '~') {
            return false;
        }
    }
    return true;
}

bool saveCredentials() {
    Credentials credentials{};
    memcpy(credentials.ssid, ssid, sizeof(ssid));
    memcpy(credentials.password, password, sizeof(password));
    memcpy(credentials.key, apiKey, sizeof(apiKey));
    Preferences storage;
    const bool saved = storage.begin(kCredentialNamespace) &&
                       storage.putBytes(kCredentialKey, &credentials, sizeof(credentials)) == sizeof(credentials);
    memset(&credentials, 0, sizeof(credentials));
    return saved;
}

bool eraseCredentials() {
    Preferences storage;
    return storage.begin(kCredentialNamespace) &&
           (!storage.isKey(kCredentialKey) || storage.remove(kCredentialKey));
}
#endif

void setStatus(Status next) {
    const Status previous = current.exchange(next);
    if (next != previous) {
        Serial.printf("Network: %s\n", status());
    }
}

void pause(uint32_t milliseconds) {
    vTaskDelay(pdMS_TO_TICKS(milliseconds));
}

#ifndef PRESENCE_INSTANCES
int probeHttps() {
    WiFiClientSecure client;
    client.setCACert(kXriftProbeRoot);
    client.setHandshakeTimeout(8);
    HTTPClient http;
    http.setConnectTimeout(5000);
    http.setTimeout(5000);
    if (!http.begin(client, kUrl)) {
        return -1;
    }
    const int result = http.GET();
    http.end();
    return result;
}
#endif

void run(void*) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    uint32_t wifiBackoff = 2000;
#ifndef PRESENCE_INSTANCES
    uint32_t probeBackoff = 5000;
#endif
    uint32_t nextAttempt = 0;
    uint32_t nextProbe = 0;
    bool clockStarted = false;
    bool connected = false;
    uint32_t joinStarted = 0;
    bool joining = false;
#ifdef PRESENCE_INSTANCES
    instances::RateLimit rate;
    int authError = 0;
#endif
    for (;;) {
#ifdef PRESENCE_INSTANCES
        if (stopRequested.load()) {
            updateDeadline.store(kNoUpdate);
            WiFi.disconnect(true, true);
            workerStopped.store(true);
            vTaskDelete(nullptr);
            return;
        }
#endif
        const uint32_t now = millis();
        if (WiFi.status() != WL_CONNECTED) {
#ifdef PRESENCE_INSTANCES
            updateDeadline.store(kNoUpdate);
#endif
            if (connected) {
#ifdef PRESENCE_INSTANCES
                instances::invalidate();
#endif
                setStatus(Status::Offline);
                connected = false;
                nextAttempt = now + wifiBackoff;
            }
            if (joining && now - joinStarted >= 12000) {
                WiFi.disconnect();
                joining = false;
                setStatus(Status::Offline);
                nextAttempt = now + wifiBackoff;
                wifiBackoff = min(wifiBackoff * 2, kMaxBackoff);
            }
            if (!joining && static_cast<int32_t>(now - nextAttempt) >= 0) {
                setStatus(Status::Joining);
                WiFi.begin(ssid, password);
                joinStarted = now;
                joining = true;
            }
        } else {
            if (!connected) {
                joining = false;
                connected = true;
                wifiBackoff = 2000;
#ifndef PRESENCE_INSTANCES
                probeBackoff = 5000;
                nextProbe = now;
#endif
            }
            if (!clockStarted) {
                configTime(0, 0, "time.cloudflare.com", "time.google.com");
                clockStarted = true;
            }
            if (time(nullptr) < kClockFloor) {
                updateDeadline.store(kNoUpdate);
                setStatus(Status::Clock);
#ifdef PRESENCE_INSTANCES
            } else if (authError) {
                updateDeadline.store(kNoUpdate);
                setStatus(authError == 401 ? Status::AuthRequired : Status::Forbidden);
            } else if (static_cast<int32_t>(now - nextProbe) >= 0 && time(nullptr) >= rate.blockedUntil) {
                updateDeadline.store(kUpdating);
                if (!instances::snapshot().fresh) {
                    setStatus(Status::Checking);
                }
                const int result = instances::fetch(apiKey, rate, stopRequested);
                if (stopRequested.load()) {
                    continue;
                }
                Serial.printf("XRift instances HTTP: %d\n", result);
                nextProbe = millis() + kProbeInterval;
                if (result == 200) {
                    if (remember && !stopRequested.load()) {
                        const bool saved = saveCredentials();
                        remember = false;
                        Serial.println(saved ? "Credentials saved (NVS)" : "Credential save failed");
                    }
                    setStatus(Status::Reachable);
                    instances::fetchFriends(apiKey, rate, stopRequested);
                } else {
                    instances::invalidate();
                    if (result == 401 || result == 403) {
                        authError = result;
                    }
                    setStatus(result == 401 ? Status::AuthRequired :
                              result == 403 ? Status::Forbidden : Status::Error);
                }
                if (authError) {
                    updateDeadline.store(kNoUpdate);
                }
            } else if (current.load() == Status::Reachable && time(nullptr) >= rate.blockedUntil) {
                instances::fetchSelectedWorld(apiKey, rate, stopRequested);
#else
            } else if (static_cast<int32_t>(now - nextProbe) >= 0) {
                setStatus(Status::Checking);
                const int result = probeHttps();
                Serial.printf("XRift HTTPS: %d\n", result);
                const bool reachable = result == 401 || (result >= 200 && result < 300);
                if (reachable) {
                    setStatus(result == 401 ? Status::AuthRequired : Status::Reachable);
                    nextProbe = millis() + kProbeInterval;
                    probeBackoff = 5000;
                } else {
                    setStatus(Status::Error);
                    nextProbe = millis() + (result == 429 ? kMaxBackoff : probeBackoff);
                    probeBackoff = min(probeBackoff * 2, kMaxBackoff);
                }
#endif
            }
        }
#ifdef PRESENCE_INSTANCES
        const time_t wallTime = time(nullptr);
        if (connected && !authError && wallTime >= kClockFloor) {
            const uint32_t currentMs = millis();
            const int32_t remainingMs = static_cast<int32_t>(nextProbe - currentMs);
            const uint32_t scheduled = remainingMs > 0 ? remainingMs : 0;
            const uint32_t blocked = rate.blockedUntil > wallTime ? (rate.blockedUntil - wallTime) * 1000U : 0;
            const uint32_t deadline = currentMs + max(scheduled, blocked);
            updateDeadline.store(deadline <= kUpdating ? kUpdating + 1 : deadline);
        }
#endif
        pause(250);
    }
}

#ifdef PRESENCE_INSTANCES
bool startWorker() {
    stopRequested.store(false);
    workerStopped.store(false);
    started = xTaskCreate(run, "wifi-instances", 16384, nullptr, 1, nullptr) == pdPASS;
    return started;
}

void finishRequest() {
    started = false;
    remember = false;
    memset(ssid, 0, sizeof(ssid));
    memset(password, 0, sizeof(password));
    memset(apiKey, 0, sizeof(apiKey));
    instances::reset();
    setStatus(Status::Setup);
    if (request == Request::Forget) {
        Serial.println(eraseCredentials() ? "Credentials cleared" : "Credential clear failed");
    } else {
        Serial.println("Setup ready");
    }
    request = Request::None;
}
#endif
}  // namespace

Status state() {
    return current.load();
}

int nextUpdateSeconds() {
    const uint32_t deadline = updateDeadline.load();
    if (deadline == kNoUpdate) {
        return -1;
    }
    if (deadline == kUpdating) {
        return 0;
    }
    const int32_t remaining = static_cast<int32_t>(deadline - millis());
    return remaining > 0 ? (remaining - 1) / 1000 + 1 : 0;
}

const char* status() {
    switch (state()) {
        case Status::Setup: return "WiFi setup";
        case Status::Joining: return "WiFi join";
        case Status::Offline: return "WiFi offline";
        case Status::Clock: return "Time sync";
        case Status::Checking: return "HTTPS check";
        case Status::AuthRequired: return "API 401";
        case Status::Forbidden: return "API 403";
        case Status::Reachable: return "API reachable";
        case Status::Error: return "HTTPS retry";
    }
    return "";
}

#ifdef PRESENCE_INSTANCES
void restore() {
    Preferences storage;
    Credentials saved{};
    if (!storage.begin(kCredentialNamespace, true) ||
        !storage.isKey(kCredentialKey) ||
        storage.getBytesLength(kCredentialKey) != sizeof(saved) ||
        storage.getBytes(kCredentialKey, &saved, sizeof(saved)) != sizeof(saved)) {
        return;
    }
    const size_t ssidLength = strnlen(saved.ssid, sizeof(saved.ssid));
    const size_t passLength = strnlen(saved.password, sizeof(saved.password));
    if (ssidLength > 0 && ssidLength < sizeof(saved.ssid) &&
        passLength >= 8 && passLength < sizeof(saved.password) &&
        validKey(saved.key, strnlen(saved.key, sizeof(saved.key)))) {
        memcpy(ssid, saved.ssid, sizeof(ssid));
        memcpy(password, saved.password, sizeof(password));
        memcpy(apiKey, saved.key, sizeof(apiKey));
        Serial.println(startWorker() ? "Saved credentials loaded" : "Could not start saved connection");
    }
    memset(&saved, 0, sizeof(saved));
}
#endif

void pollUsb(bool (*handleLine)(const char*)) {
    static char input[134] = {};
    static size_t length = 0;
    static bool invalid = false;
#ifdef PRESENCE_INSTANCES
    if (request != Request::None && workerStopped.load()) {
        finishRequest();
    }
#endif
    while (Serial.available()) {
        const int ch = Serial.read();
#ifndef PRESENCE_INSTANCES
        if (started) {
            continue;
        }
#endif
        if (ch != '\n') {
            if (ch == '\r') {
                continue;
            }
            if (ch == 0 || length == sizeof(input) - 1) {
                invalid = true;
            } else {
                input[length++] = ch;
            }
            continue;
        }
        input[length] = 0;
        if (!invalid && handleLine && handleLine(input)) {
            length = 0;
            continue;
        }
#ifdef PRESENCE_INSTANCES
        if (!invalid && (strcmp(input, "SETUP") == 0 || strcmp(input, "FORGET") == 0)) {
            if (request == Request::None) {
                request = input[0] == 'F' ? Request::Forget : Request::Setup;
                if (started) {
                    stopRequested.store(true);
                } else {
                    finishRequest();
                }
            }
            length = 0;
            continue;
        }
        if (started || request != Request::None) {
            memset(input, 0, sizeof(input));
            length = 0;
            invalid = false;
            continue;
        }
        if (!invalid && strcmp(input, "REMEMBER") == 0) {
            remember = true;
            length = 0;
            continue;
        }
        if (!invalid && strncmp(input, "KEY\t", 4) == 0) {
            const bool keyValid = validKey(input + 4, length - 4);
            if (keyValid) {
                memcpy(apiKey, input + 4, length - 3);
            } else {
                memset(apiKey, 0, sizeof(apiKey));
            }
            memset(input, 0, sizeof(input));
            length = 0;
            Serial.println(keyValid ? "API config accepted (RAM)" : "API config rejected");
            continue;
        }
#endif
        char* split = length > 5 && strncmp(input, "WIFI\t", 5) == 0 ? strchr(input + 5, '\t') : nullptr;
        if (split && !invalid) {
            *split++ = 0;
            const size_t ssidLength = strlen(input + 5);
            const size_t passLength = strlen(split);
            if (ssidLength > 0 && ssidLength < sizeof(ssid) &&
                passLength >= 8 && passLength < sizeof(password) && !strchr(split, '\t')) {
                memcpy(ssid, input + 5, ssidLength + 1);
                memcpy(password, split, passLength + 1);
#ifdef PRESENCE_INSTANCES
                if (apiKey[0]) {
                    startWorker();
                }
#else
                started = xTaskCreate(run, "wifi-probe", 12288, nullptr, 1, nullptr) == pdPASS;
#endif
            }
        }
        memset(input, 0, sizeof(input));
        length = 0;
        invalid = false;
        if (!started) {
            memset(ssid, 0, sizeof(ssid));
            memset(password, 0, sizeof(password));
        }
        Serial.println(started ? "WiFi config accepted (RAM)" : "WiFi config rejected");
    }
}
}
