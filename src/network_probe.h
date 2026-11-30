#pragma once

#include <time.h>

namespace network_probe {
constexpr int kRefreshIntervalSeconds = 60;
constexpr time_t kClockFloor = 1767225600;  // 2026-01-01 UTC
enum class Status { Setup, Joining, Offline, Clock, Checking, AuthRequired, Forbidden, Reachable, Error };

void pollUsb(bool (*handleLine)(const char*) = nullptr);
void restore();
Status state();
// -1 when there is no scheduled instance refresh, 0 during refresh.
int nextUpdateSeconds();
const char* status();
}
