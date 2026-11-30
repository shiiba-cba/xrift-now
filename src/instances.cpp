#include "instances.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <array>
#include <ctype.h>
#include <limits.h>
#include <memory>
#include <new>

#include "xrift_probe_ca.h"

namespace instances {
namespace {
constexpr unsigned kPageSize = 50;
constexpr unsigned kMaxPages = 16;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
Snapshot latest;
Rooms latestRooms;
Friends latestFriends;
using FriendId = std::array<char, 37>;
// Only the network task accesses the ID list, except when resetting after it stops.
std::unique_ptr<FriendId[]> latestFriendIds;
bool latestFriendIdsComplete = false;
bool friendsForbidden = false;
constexpr uint32_t kNameLifetime = 24 * 60 * 60 * 1000;
constexpr uint32_t kNameRetry = 15 * 60 * 1000;
constexpr int kRequestReserve = kMaxPages;
struct World {
    char id[37] = {};
    char name[81] = {};
    uint32_t retryAt = 0;
};
World worlds[16];
unsigned nextWorld = 0;
char selectedWorld[37] = {};
bool worldLookupForbidden = false;
uint32_t lastWorldRequest = 0;
bool madeWorldRequest = false;

World* cachedWorld(const char* id) {
    for (auto& world : worlds) {
        if (strcmp(world.id, id) == 0) {
            return &world;
        }
    }
    return nullptr;
}

bool validId(const char* id) {
    if (strlen(id) != 36) {
        return false;
    }
    for (unsigned i = 0; i < 36; ++i) {
        const char c = id[i];
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        if (dash ? c != '-' : !isxdigit(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    return true;
}

struct Page {
    unsigned rows = 0;
    unsigned total = 0;
    int people = 0;
    unsigned occupied = 0;
};

struct JsonMemory {
    void* allocate(size_t size) {
        return psramFound() ? ps_malloc(size) : malloc(size);
    }
    void deallocate(void* memory) {
        free(memory);
    }
    void* reallocate(void* memory, size_t size) {
        return psramFound() ? ps_realloc(memory, size) : realloc(memory, size);
    }
};

void copyName(char (&name)[81], const char* source) {
    size_t written = 0;
    while (source[written] && written < sizeof(name) - 1) {
        const unsigned char c = source[written];
        name[written++] = c < 32 ? ' ' : c;
    }
    // If we cut inside a character, drop the partial UTF-8 sequence.
    if (source[written]) {
        while (written && (static_cast<unsigned char>(source[written]) & 0xC0) == 0x80) {
            --written;
        }
    }
    name[written] = '\0';
}

void readRoom(JsonVariantConst row, int count, Rooms& rooms) {
    const char* id = row["id"] | "";
    if (count == 0 || !validId(id)) {
        return;
    }
    Room room;
    memcpy(room.id, id, sizeof(room.id));
    const char* worldId = row["worldId"] | "";
    if (validId(worldId)) {
        memcpy(room.worldId, worldId, sizeof(room.worldId));
    }
    room.people = count;
    const JsonVariantConst capacity = row["maxCapacity"];
    room.capacity = capacity.is<int>() ? max(0, capacity.as<int>()) : 0;
    for (JsonVariantConst participant : row["participants"].as<JsonArrayConst>()) {
        const char* name = participant["displayName"] | "";
        if (*name && room.nameCount < kParticipantLimit) {
            copyName(room.names[room.nameCount++], name);
        }
    }
    rooms.offer(room);
}

int get(HTTPClient& http, WiFiClientSecure& client, const char* url, const char* key, RateLimit& rate) {
    client.setCACert(kXriftProbeRoot);
    client.setHandshakeTimeout(8);
    http.useHTTP10(true);  // getStream() supplies the JSON without chunk framing.
    http.setConnectTimeout(5000);
    http.setTimeout(5000);
    if (!http.begin(client, url)) {
        return -1;
    }
    const char* headers[] = {"X-RateLimit-Reset", "X-RateLimit-Remaining"};
    http.collectHeaders(headers, 2);
    http.addHeader("Authorization", String("Bearer ") + key);
    const int status = http.GET();
    if (status > 0) {
        rate.reset = strtoll(http.header(headers[0]).c_str(), nullptr, 10);
        const String header = http.header(headers[1]);
        char* end = nullptr;
        const long remaining = strtol(header.c_str(), &end, 10);
        rate.remaining = header.length() && !*end && remaining >= 0 && remaining <= INT_MAX
                         ? static_cast<int>(remaining) : -1;
    }
    if (status == 429) {
        const time_t now = time(nullptr);
        rate.blockedUntil = rate.reset > now ? rate.reset : now + 60;
    }
    return status;
}

int fetchPage(const char* key, unsigned offset, Page& page, Rooms& rooms, RateLimit& rate) {
    WiFiClientSecure client;
    HTTPClient http;
    char url[96];
    snprintf(url, sizeof(url), "https://api.xrift.net/api/public/v1/instances?limit=%u&offset=%u",
             kPageSize, offset);
    const int status = get(http, client, url, key, rate);
    if (status != 200) {
        return status;
    }

    StaticJsonDocument<384> filter;
    filter["data"][0]["id"] = true;
    filter["data"][0]["worldId"] = true;
    filter["data"][0]["currentUsers"] = true;
    filter["data"][0]["maxCapacity"] = true;
    filter["data"][0]["participants"][0]["displayName"] = true;
    filter["pagination"]["total"] = true;
    filter["pagination"]["offset"] = true;
    BasicJsonDocument<JsonMemory> json(53248);
    const auto error = deserializeJson(json, http.getStream(), DeserializationOption::Filter(filter));
    if (error) {
        Serial.printf("Instances JSON: %s\n", error.c_str());
        return -1;
    }
    const JsonArrayConst data = json["data"];
    const JsonVariantConst total = json["pagination"]["total"];
    const JsonVariantConst reportedOffset = json["pagination"]["offset"];
    if (data.isNull() || !total.is<unsigned>() || !reportedOffset.is<unsigned>() ||
        reportedOffset.as<unsigned>() != offset || data.size() > kPageSize) {
        return -1;
    }
    page.rows = data.size();
    page.total = total.as<unsigned>();
    for (JsonVariantConst row : data) {
        const JsonVariantConst users = row["currentUsers"];
        if (!users.is<int>() || users.as<int>() < 0 || users.as<int>() > INT_MAX - page.people) {
            return -1;
        }
        const int count = users.as<int>();
        page.people += count;
        page.occupied += count > 0;
        readRoom(row, count, rooms);
    }
    return 200;
}
}  // namespace

int fetch(const char* key, RateLimit& rate, const std::atomic<bool>& cancelled) {
    unsigned offset = 0;
    unsigned expectedTotal = 0;
    int people = 0;
    unsigned occupied = 0;
    Rooms rooms;
    for (unsigned i = 0; i < kMaxPages; ++i) {
        Page page;
        const int status = fetchPage(key, offset, page, rooms, rate);
        if (cancelled.load()) {
            return -1;
        }
        if (status != 200) {
            return status;
        }
        if (i == 0) {
            expectedTotal = page.total;
        }
        const unsigned next = offset + page.rows;
        if (page.total != expectedTotal || next > expectedTotal ||
            page.people > INT_MAX - people || (page.rows == 0 && next != expectedTotal)) {
            return -1;
        }
        people += page.people;
        occupied += page.occupied;
        if (next == expectedTotal) {
            const uint32_t now = millis();
            portENTER_CRITICAL(&lock);
            latest.accept(people, occupied, now);
            latestRooms = rooms;
            portEXIT_CRITICAL(&lock);
            Serial.printf("Instances: people=%d occupied=%u pages=%u slots=%u\n", people, occupied, i + 1, rooms.count);
            return 200;
        }
        offset = next;
    }
    return -1;
}

void fetchFriends(const char* key, RateLimit& rate, const std::atomic<bool>& cancelled) {
    if (friendsForbidden || cancelled.load() || time(nullptr) < rate.blockedUntil ||
        (rate.remaining >= 0 && rate.remaining <= kRequestReserve && time(nullptr) < rate.reset)) {
        return;
    }
    WiFiClientSecure client;
    HTTPClient http;
    int status = get(http, client, "https://api.xrift.net/api/public/v1/friends/online", key, rate);
    const std::unique_ptr<Friends> snapshot(new (std::nothrow) Friends);
    if (!snapshot) {
        return;
    }
    auto& result = *snapshot;
    std::unique_ptr<FriendId[]> friendIds;
    bool friendIdsComplete = false;
    unsigned iconCount = 0;
    unsigned rejectedIcons = 0;
    if (status == 200) {
        StaticJsonDocument<192> filter;
        filter["data"][0]["user"]["id"] = true;
        filter["data"][0]["user"]["displayName"] = true;
        filter["data"][0]["user"]["userIconUrl"] = true;
        BasicJsonDocument<JsonMemory> json(128 * 1024);
        if (!deserializeJson(json, http.getStream(), DeserializationOption::Filter(filter))) {
            const JsonArrayConst data = json["data"];
            if (!data.isNull() && data.size() <= INT_MAX) {
                result.count = static_cast<int>(data.size());
                if (result.count > 0) {
                    friendIds.reset(new (std::nothrow) FriendId[result.count]);
                }
                friendIdsComplete = result.count == 0 || static_cast<bool>(friendIds);
                unsigned idIndex = 0;
                for (JsonVariantConst row : data) {
                    if (friendIdsComplete) {
                        const char* id = row["user"]["id"] | "";
                        if (*id && strlen(id) < FriendId{}.size()) {
                            auto& entry = friendIds[idIndex++];
                            entry.fill('\0');
                            strlcpy(entry.data(), id, entry.size());
                        } else {
                            friendIdsComplete = false;
                        }
                    }
                    const char* name = row["user"]["displayName"] | "";
                    if (*name && result.namesShown < kFriendSlots) {
                        const unsigned index = result.namesShown++;
                        copyName(result.names[index], name);
                        const char* url = row["user"]["userIconUrl"] | "";
                        if (strncmp(url, "https://", 8) == 0 && strlen(url) < kIconUrlSize) {
                            strlcpy(result.iconUrls[index], url, kIconUrlSize);
                            ++iconCount;
                        } else if (*url) {
                            ++rejectedIcons;
                        }
                    }
                }
            }
        }
        if (result.count < 0) {
            status = -1;
        }
    }
    if (cancelled.load()) {
        return;
    }
    friendsForbidden = status == 403;
    result.status = status;
    result.updatedAt = millis();
    if (friendIdsComplete && result.count > 1) {
        std::sort(friendIds.get(), friendIds.get() + result.count);
    }
    bool newcomer = false;
    if (friendIdsComplete && latestFriendIdsComplete && result.count > 0 &&
        latestFriends.count >= 0 && result.updatedAt - latestFriends.updatedAt < kFriendsFreshMs) {
        if (latestFriends.count == 0) {
            newcomer = true;
        } else {
            const auto* first = latestFriendIds.get();
            newcomer = std::any_of(friendIds.get(), friendIds.get() + result.count, [&](const FriendId& id) {
                return !std::binary_search(first, first + latestFriends.count, id);
            });
        }
    }
    latestFriendIds = std::move(friendIds);
    latestFriendIdsComplete = friendIdsComplete;
    portENTER_CRITICAL(&lock);
    result.arrivals = latestFriends.arrivals + newcomer;
    latestFriends = result;
    portEXIT_CRITICAL(&lock);
    Serial.printf("XRift online friends HTTP: %d; shown=%u icons=%u rejected=%u\n",
                  status, result.namesShown, iconCount, rejectedIcons);
}

void friendsSnapshot(Friends& friends) {
    portENTER_CRITICAL(&lock);
    friends = latestFriends;
    portEXIT_CRITICAL(&lock);
}

void worldName(const Room* room, bool fresh, char (&name)[81]) {
    name[0] = '\0';
    const char* id = room ? room->worldId : "";
    portENTER_CRITICAL(&lock);
    if (fresh) {
        strcpy(selectedWorld, id);
    } else {
        selectedWorld[0] = '\0';
    }
    if (*id) {
        const World* world = cachedWorld(id);
        if (world) {
            memcpy(name, world->name, sizeof(name));
        }
    }
    portEXIT_CRITICAL(&lock);
}

void fetchSelectedWorld(const char* key, RateLimit& rate, const std::atomic<bool>& cancelled) {
    const uint32_t now = millis();
    if (worldLookupForbidden || rate.remaining <= kRequestReserve ||
        time(nullptr) >= rate.reset || cancelled.load() ||
        (madeWorldRequest && now - lastWorldRequest < 10000)) {
        return;
    }

    char id[37] = {};
    portENTER_CRITICAL(&lock);
    if (*selectedWorld) {
        const World* world = cachedWorld(selectedWorld);
        if (!world || static_cast<int32_t>(now - world->retryAt) >= 0) {
            memcpy(id, selectedWorld, sizeof(id));
        }
    }
    portEXIT_CRITICAL(&lock);
    if (!*id) {
        return;
    }

    madeWorldRequest = true;
    lastWorldRequest = now;
    WiFiClientSecure client;
    HTTPClient http;
    char url[96];
    snprintf(url, sizeof(url), "https://api.xrift.net/api/public/v1/worlds/%s", id);
    const int status = get(http, client, url, key, rate);
    if (cancelled.load()) {
        return;
    }
    Serial.printf("XRift world HTTP: %d\n", status);
    if (status == 401 || status == 403) {
        worldLookupForbidden = true;
        return;
    }
    if (status == 429) {
        return;
    }

    char name[81] = {};
    if (status == 200) {
        StaticJsonDocument<128> filter;
        filter["data"]["name"] = true;
        BasicJsonDocument<JsonMemory> json(4096);
        if (!deserializeJson(json, http.getStream(), DeserializationOption::Filter(filter))) {
            copyName(name, json["data"]["name"] | "");
        }
    }

    portENTER_CRITICAL(&lock);
    World* world = cachedWorld(id);
    if (!world) {
        world = &worlds[nextWorld];
        nextWorld = (nextWorld + 1) % (sizeof(worlds) / sizeof(worlds[0]));
        *world = World{};
        memcpy(world->id, id, sizeof(world->id));
    }
    if (*name) {
        memcpy(world->name, name, sizeof(world->name));
    }
    world->retryAt = millis() + (*name ? kNameLifetime : kNameRetry);
    portEXIT_CRITICAL(&lock);
}

Snapshot snapshot(Rooms* rooms) {
    portENTER_CRITICAL(&lock);
    const Snapshot copy = latest;
    if (rooms) {
        *rooms = latestRooms;
    }
    portEXIT_CRITICAL(&lock);
    return copy;
}

void invalidate() {
    portENTER_CRITICAL(&lock);
    latest.fresh = false;
    latestFriends.count = -1;
    portEXIT_CRITICAL(&lock);
}

void reset() {
    latestFriendIds.reset();
    latestFriendIdsComplete = false;
    portENTER_CRITICAL(&lock);
    latest = Snapshot{};
    latestRooms = Rooms{};
    latestFriends.count = -1;
    latestFriends.namesShown = 0;
    latestFriends.status = 0;
    latestFriends.updatedAt = 0;
    friendsForbidden = false;
    for (auto& world : worlds) {
        world = World{};
    }
    nextWorld = 0;
    selectedWorld[0] = '\0';
    worldLookupForbidden = false;
    madeWorldRequest = false;
    portEXIT_CRITICAL(&lock);
}
}
