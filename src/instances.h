#pragma once

#include <atomic>
#include <stdint.h>
#include <string.h>
#include <time.h>

namespace instances {
constexpr unsigned kRoomSlots = 7;
constexpr unsigned kParticipantLimit = 5;

struct Room {
    char id[37] = {};
    char worldId[37] = {};
    int people = 0;
    int capacity = 0;
    unsigned nameCount = 0;
    char names[kParticipantLimit][81] = {};
};

struct Rooms {
    Room ranked[kRoomSlots];
    unsigned count = 0;

    void offer(const Room& room) {
        for (unsigned i = 0; i < count; ++i) {
            if (strcmp(ranked[i].id, room.id) == 0) {
                return;
            }
        }
        unsigned index = 0;
        while (index < count && (ranked[index].people > room.people ||
               (ranked[index].people == room.people && strcmp(ranked[index].id, room.id) < 0))) {
            ++index;
        }
        if (index == kRoomSlots) {
            return;
        }
        if (count < kRoomSlots) {
            ++count;
        }
        for (unsigned i = count - 1; i > index; --i) {
            ranked[i] = ranked[i - 1];
        }
        ranked[index] = room;
    }
};

struct Snapshot {
    int people = -1;
    unsigned occupied = 0;
    uint32_t updatedAt = 0;
    bool fresh = false;

    void accept(int count, unsigned rooms, uint32_t now) {
        people = count;
        occupied = rooms;
        updatedAt = now;
        fresh = true;
    }
};

constexpr unsigned kFriendSlots = 24;
constexpr uint32_t kFriendsFreshMs = 150000;
constexpr size_t kIconUrlSize = 384;

struct Friends {
    int count = -1;
    unsigned arrivals = 0;
    unsigned namesShown = 0;
    uint32_t updatedAt = 0;
    int status = 0;
    char names[kFriendSlots][81] = {};
    char iconUrls[kFriendSlots][kIconUrlSize] = {};
};

struct RateLimit {
    time_t reset = 0;
    int remaining = -1;
    time_t blockedUntil = 0;
};

// Returns HTTP status on protocol errors, or a negative value for transport/parse failure.
int fetch(const char* key, RateLimit& rate, const std::atomic<bool>& cancelled);
void fetchFriends(const char* key, RateLimit& rate, const std::atomic<bool>& cancelled);
void friendsSnapshot(Friends& friends);
void worldName(const Room* room, bool fresh, char (&name)[81]);
void fetchSelectedWorld(const char* key, RateLimit& rate, const std::atomic<bool>& cancelled);
Snapshot snapshot(Rooms* rooms = nullptr);
void invalidate();
void reset();
}
