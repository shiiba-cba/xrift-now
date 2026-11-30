#pragma once

#include <M5Unified.h>

namespace friend_icons {
constexpr int kSize = 80;
constexpr int kStandbySize = 40;
void begin();
uint32_t revision();
void prefetch(const char* url);
bool draw(lgfx::LGFXBase& lcd, const char* url, int x, int y, int size);
}
