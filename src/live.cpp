#include <Arduino.h>
#include <M5Unified.h>
#include <Preferences.h>

#include "friend_icons.h"
#include "instances.h"
#include "network_probe.h"
#include "port_a.h"

extern const uint8_t japaneseVlw[] asm("_binary_assets_noto_sans_jp_16_vlw_start");
extern const uint8_t arrivalDoorbellStart[] asm("_binary_assets_arrival_spring_bell_wav_start");
extern const uint8_t arrivalDoorbellEnd[] asm("_binary_assets_arrival_spring_bell_wav_end");

namespace {
// Own the VLW independently so setFont() can switch to the large numbers.
lgfx::PointerWrapper japaneseFontData(japaneseVlw);
lgfx::VLWfont smoothJapaneseFont;
bool smoothJapaneseAvailable = false;
bool useSmoothJapanese = true;

void setJapaneseFont(lgfx::LGFXBase& lcd) {
    if (smoothJapaneseAvailable && useSmoothJapanese) {
        lcd.setFont(&smoothJapaneseFont);
    } else {
        lcd.setFont(&fonts::lgfxJapanGothicP_16);
    }
}

using network_probe::Status;
constexpr uint32_t kBackground = 0x0A0A0F;
constexpr uint32_t kCard = 0x1A1025;
constexpr uint32_t kOutline = 0x3A2C52;
constexpr uint32_t kText = 0xF5F1FF;
constexpr uint32_t kMutedText = 0xC0B4D5;
constexpr uint32_t kLavender = 0xC084FC;
constexpr uint32_t kBrandPurple = 0x5B3BAF;
constexpr uint32_t kGreen = 0x78E6B4;
constexpr uint32_t kAmber = 0xFFCC79;
constexpr int kSamples = 12;
constexpr unsigned kFriendsPerPage = 5;
constexpr int kNameRowPitch = 20;
constexpr uint32_t kBrightnessSaveDelayMs = 750;
constexpr int kMinBrightness = 10;
constexpr char kBrightnessKey[] = "brightness";
constexpr char kStandbyKey[] = "standby";
constexpr char kStandbyModeKey[] = "standby-mode";
constexpr char kQuietHoursKey[] = "quiet-hours";
constexpr int kMinutesPerDay = 24 * 60;
constexpr int kJapanOffsetMinutes = 9 * 60;
enum class StandbyMode : uint8_t { Disabled, Clock, Sleep };
constexpr uint32_t kStandbyAfterMs = 10 * 60 * 1000;
constexpr uint32_t kDisplayOffAfterMs = 30 * 60 * 1000;
constexpr int kStandbyMaxBrightness = 20;
// ILI9342C needs 120 ms for each sleep transition (sections 8.2.11 and 8.2.12).
constexpr uint32_t kLcdSleepTransitionMs = 120;
constexpr uint32_t kStandbyStepMs = 2 * 60 * 1000;
constexpr uint32_t kStandbyMoveMs = 900;
constexpr uint32_t kStandbyFrameMs = 50;
constexpr uint32_t kStandbyBackground = 0x0A0A0F;

struct Point {
    int x;
    int y;
};
constexpr Point kStandbyPositions[] = {{160, 115}, {115, 80}, {205, 140}, {205, 80}, {115, 140}};
constexpr unsigned kStandbyPositionCount = sizeof(kStandbyPositions) / sizeof(kStandbyPositions[0]);

struct Standby {
    explicit Standby(uint32_t now) : lastActivity(now) {}

    uint32_t lastActivity;
    uint32_t positionAt = 0;
    unsigned positionIndex = 0;
    bool active = false;
    bool displayOff = false;
    bool hasMoved = false;

    bool update(uint32_t now, StandbyMode mode, bool input) {
        const bool wasActive = active;
        const bool wasOff = displayOff;
        if (mode == StandbyMode::Disabled || input) {
            lastActivity = now;
            active = false;
        } else if (!active && now - lastActivity >= kStandbyAfterMs) {
            active = true;
            positionAt = now;
            positionIndex = 0;
            hasMoved = false;
        } else if (active && !displayOff && now - positionAt >= kStandbyStepMs) {
            positionAt = now;
            positionIndex = (positionIndex + 1) % kStandbyPositionCount;
            hasMoved = true;
        }
        displayOff = active && mode == StandbyMode::Sleep &&
            (displayOff || now - lastActivity >= kDisplayOffAfterMs);
        return active != wasActive || displayOff != wasOff;
    }

    Point position(uint32_t now) const {
        const Point next = kStandbyPositions[positionIndex];
        const uint32_t elapsed = now - positionAt;
        if (!hasMoved || elapsed >= kStandbyMoveMs) {
            return next;
        }
        const Point prior = kStandbyPositions[(positionIndex + kStandbyPositionCount - 1) % kStandbyPositionCount];
        const int fraction = static_cast<int>(elapsed);
        const int duration = static_cast<int>(kStandbyMoveMs);
        return {prior.x + (next.x - prior.x) * fraction / duration,
                prior.y + (next.y - prior.y) * fraction / duration};
    }
};

enum class Adjustment { Volume, Brightness };

bool byteReady = false;
bool encoderReady = false;
int volume = 30;
int brightness = 65;
Adjustment adjustment = Adjustment::Volume;
Preferences settings;
bool settingsAvailable = false;
StandbyMode standbyMode = StandbyMode::Clock;
uint32_t quietHours = 0;
bool brightnessSavePending = false;
uint32_t brightnessChangedAt = 0;
M5Canvas canvas(&M5.Display);
bool buffered = false;
int samples[kSamples];
int sampleCount = 0;
unsigned selected = 0;

bool isQuietTime(time_t now) {
    if (!quietHours) {
        return false;
    }
    if (now < network_probe::kClockFloor) {
        return true;
    }
    const unsigned minute = (now / 60 + kJapanOffsetMinutes) % kMinutesPerDay;
    const unsigned start = quietHours / kMinutesPerDay;
    const unsigned end = quietHours % kMinutesPerDay;
    return start < end ? minute >= start && minute < end : minute >= start || minute < end;
}

bool handleSettingsCommand(const char* line) {
    if (strncmp(line, "QUIET ", 6) == 0) {
        const char* value = line + 6;
        uint32_t requested = 0;
        if (strcmp(value, "OFF") != 0) {
            unsigned start = 0, end = 0;
            int consumed = 0;
            if (sscanf(value, "%4u %4u%n", &start, &end, &consumed) != 2 ||
                value[consumed] || start >= kMinutesPerDay || end >= kMinutesPerDay || start == end) {
                Serial.println("Invalid quiet hours");
                return true;
            }
            requested = start * kMinutesPerDay + end;
        }
        if (!settingsAvailable ||
            (requested != quietHours && settings.putUInt(kQuietHoursKey, requested) != sizeof(requested))) {
            Serial.println("Quiet hours save failed");
            return true;
        }
        quietHours = requested;
        Serial.println("Quiet hours saved");
        return true;
    }
    StandbyMode requested;
    const char* reply;
    if (strcmp(line, "STANDBY ON") == 0) {
        requested = StandbyMode::Clock;
        reply = "Standby enabled";
    } else if (strcmp(line, "STANDBY SLEEP") == 0) {
        requested = StandbyMode::Sleep;
        reply = "Standby sleep enabled";
    } else if (strcmp(line, "STANDBY OFF") == 0) {
        requested = StandbyMode::Disabled;
        reply = "Standby disabled";
    } else {
        return false;
    }
    if (!settingsAvailable ||
        (requested != standbyMode &&
         settings.putUChar(kStandbyModeKey, static_cast<uint8_t>(requested)) != sizeof(uint8_t))) {
        Serial.println("Standby setting save failed");
        return true;
    }
    standbyMode = requested;
    Serial.println(reply);
    return true;
}

const char* label(Status status) {
    switch (status) {
        case Status::Setup: return "設定待ち";
        case Status::Joining: return "接続中";
        case Status::Offline: return "通信断";
        case Status::Clock: return "時刻同期";
        case Status::Checking: return "取得中";
        case Status::AuthRequired: return "キー無効";
        case Status::Forbidden: return "権限不足";
        case Status::Reachable: return "接続済み";
        case Status::Error: return "取得失敗";
    }
    return "";
}

void addSample(int value) {
    if (sampleCount == kSamples) {
        for (int i = 1; i < kSamples; ++i) {
            samples[i - 1] = samples[i];
        }
        --sampleCount;
    }
    samples[sampleCount++] = value;
}

void drawTrend(lgfx::LGFXBase& lcd) {
    constexpr int x0 = 212;
    constexpr int spacing = 7;
    constexpr int bottom = 104;
    lcd.drawFastHLine(x0, bottom, (kSamples - 1) * spacing + 1, kOutline);
    int peak = 1;
    for (int i = 0; i < sampleCount; ++i) {
        peak = max(peak, samples[i]);
    }
    int lastX = 0;
    int lastY = 0;
    for (int i = 0; i < sampleCount; ++i) {
        if (samples[i] < 0) {
            lastX = 0;
            continue;
        }
        const int x = x0 + (kSamples - sampleCount + i) * spacing;
        const int y = bottom - 3 - static_cast<int>(12LL * samples[i] / peak);
        if (lastX) {
            lcd.drawLine(lastX, lastY, x, y, kLavender);
        }
        lcd.fillCircle(x, y, 2, kLavender);
        lastX = x;
        lastY = y;
    }
}

void drawFittedName(lgfx::LGFXBase& lcd, const char* name, int x, int y, int width);

void drawPresenceCard(lgfx::LGFXBase& lcd) {
    constexpr int height = 167;
    lcd.fillRoundRect(12, 45, 296, height, 12, kCard);
    lcd.drawRoundRect(12, 45, 296, height, 12, kOutline);
}

void drawPopulation(lgfx::LGFXBase& lcd, const char* people, const char* suffix, int width, uint32_t color) {
    constexpr int baseline = 89;
    const int numberWidth = width - lcd.textWidth(suffix) - 6;
    lcd.setFont(&fonts::Font4);
    if (lcd.textWidth(people) > numberWidth) {
        lcd.setFont(&fonts::Font2);
    }
    lcd.setTextDatum(lgfx::textdatum_t::baseline_left);
    lcd.setTextColor(color);
    const int digits = lcd.drawString(people, 24, baseline);
    setJapaneseFont(lcd);
    lcd.setTextColor(kMutedText);
    lcd.drawString(suffix, 30 + digits, baseline);
    lcd.setTextDatum(lgfx::textdatum_t::top_left);
}

void drawRoom(lgfx::LGFXBase& lcd, const instances::Snapshot& data, const instances::Rooms& rooms, const char* world) {
    drawPresenceCard(lcd);
    setJapaneseFont(lcd);
    lcd.setTextColor(kText);
    if (selected > rooms.count) {
        if (data.people < 0) {
            lcd.drawString("一覧を取得しています", 24, 61);
        } else {
            lcd.drawString("この番号に表示できる", 24, 61);
            lcd.drawString("インスタンスがありません", 24, 61 + kNameRowPitch);
        }
        return;
    }

    const auto& room = rooms.ranked[selected - 1];
    constexpr int qrSize = 123;  // Version 4, with three pixels per module and a four-module quiet zone.
    constexpr int qrX = 179;
    constexpr int qrY = 80;
    const int textWidth = data.fresh ? 145 : 272;
    if (data.fresh) {
        constexpr char urlPrefix[] = "https://app.xrift.net/instance/";
        char url[sizeof(urlPrefix) + sizeof(room.id) - 1];
        snprintf(url, sizeof(url), "%s%s", urlPrefix, room.id);
        lcd.qrcode(url, qrX, qrY, qrSize, 4, true);
    }

    drawFittedName(lcd, *world ? world : "ワールド名 未取得", 24, 50, 272);

    lcd.setClipRect(24, 68, textWidth, 134);

    char people[16];
    char capacity[24] = "人";
    snprintf(people, sizeof(people), "%d", room.people);
    if (room.capacity > 0) {
        snprintf(capacity, sizeof(capacity), "/ %d 人", room.capacity);
    }
    drawPopulation(lcd, people, capacity, textWidth, data.fresh ? kLavender : kAmber);
    lcd.drawFastHLine(24, 95, textWidth, kOutline);
    if (!room.nameCount) {
        lcd.drawString("参加者名なし", 24, 101);
    }
    lcd.setTextColor(kText);
    for (unsigned i = 0; i < room.nameCount; ++i) {
        const int y = 101 + static_cast<int>(i) * kNameRowPitch;
        lcd.fillCircle(27, y + 7, 2, kLavender);
        drawFittedName(lcd, room.names[i], 36, y, textWidth - 12);
    }
    lcd.clearClipRect();
}

void drawFittedName(lgfx::LGFXBase& lcd, const char* name, int x, int y, int width) {
    char text[85];
    size_t end = strlen(name);
    memcpy(text, name, end + 1);
    if (lcd.textWidth(text) > width) {
        do {
            do {
                --end;
            } while (end && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80);
            memcpy(text + end, "...", 4);
        } while (end && lcd.textWidth(text) > width);
    }
    lcd.drawString(text, x, y);
}

void drawFriends(lgfx::LGFXBase& lcd, const instances::Friends& friends, bool fresh, unsigned featured) {
    lcd.drawFastHLine(24, 109, 272, kOutline);
    lcd.setTextColor(fresh ? kText : kAmber);
    if (!fresh) {
        lcd.drawString(friends.status == 403 ? "APIキーに read:friends が必要" :
                       friends.status == 0 ? "取得結果待ち" : "取得できません", 24, 125);
        return;
    }
    const unsigned pages = (friends.namesShown + kFriendsPerPage - 1) / kFriendsPerPage;
    const unsigned page = featured / kFriendsPerPage;
    if (pages > 1) {
        char pageLabel[16];
        snprintf(pageLabel, sizeof(pageLabel), "%u/%u", page + 1, pages);
        lcd.setTextColor(kMutedText);
        lcd.setTextDatum(lgfx::textdatum_t::top_right);
        lcd.drawString(pageLabel, 196, 90);
        lcd.setTextDatum(lgfx::textdatum_t::top_left);
    }
    if (!friends.namesShown) {
        lcd.drawString(friends.count ? "表示できる名前がありません" : "オンラインのフレンドはいません", 24, 125);
        return;
    }
    const unsigned first = page * kFriendsPerPage;
    for (unsigned row = 0; row < kFriendsPerPage && first + row < friends.namesShown; ++row) {
        const int y = 112 + static_cast<int>(row) * kNameRowPitch;
        const unsigned index = first + row;
        const bool highlighted = index == featured;
        lcd.setTextColor(kText);
        if (highlighted) {
            lcd.fillRoundRect(20, y, 187, 19, 5, kBrandPurple);
        }
        lcd.fillCircle(28, y + 9, 2, highlighted ? kLavender : kMutedText);
        drawFittedName(lcd, friends.names[index], 37, y, 166);
    }

    constexpr int imageX = 216;
    constexpr int imageY = 120;
    constexpr int imageSize = friend_icons::kSize;
    if (!friend_icons::draw(lcd, friends.iconUrls[featured], imageX, imageY, imageSize)) {
        lcd.fillCircle(imageX + imageSize / 2, imageY + imageSize / 2, imageSize / 2 - 1, kOutline);
        lcd.fillCircle(imageX + 40, imageY + 28, 10, kMutedText);
        lcd.fillRoundRect(imageX + 22, imageY + 43, 36, 16, 8, kMutedText);
    }
    if (friends.namesShown > 1) {
        const unsigned next = (featured + 1) % friends.namesShown;
        friend_icons::prefetch(friends.iconUrls[next]);
    }
}

void formatJapanClock(char (&clockText)[6], time_t clockMinute) {
    strcpy(clockText, "--:--");
    if (clockMinute >= 0) {
        const time_t japanTime = (clockMinute + kJapanOffsetMinutes) * 60;
        tm local{};
        if (gmtime_r(&japanTime, &local)) {
            strftime(clockText, sizeof(clockText), "%H:%M", &local);
        }
    }
}

constexpr int kGaugeY = 221;
constexpr int kGaugeWidth = 56;
constexpr int kGaugeHeight = 10;
constexpr int kGaugeInset = 2;
constexpr int kUpdateGaugeX = 98;

int gaugeFillWidth(int percent) {
    return (kGaugeWidth - 2 * kGaugeInset) * percent / 100;
}

void drawGaugeFill(lgfx::LGFXBase& lcd, int x, int start, int end, uint32_t color) {
    lcd.fillRect(x + kGaugeInset + start, kGaugeY + kGaugeInset,
                 end - start, kGaugeHeight - 2 * kGaugeInset, color);
}

void drawFooterGauge(lgfx::LGFXBase& lcd, int x, int percent, uint32_t color) {
    const int fill = gaugeFillWidth(percent);
    lcd.fillRoundRect(x, kGaugeY, kGaugeWidth, kGaugeHeight, 3, kOutline);
    lcd.drawRoundRect(x, kGaugeY, kGaugeWidth, kGaugeHeight, 3, kBrandPurple);
    if (fill > 0) {
        drawGaugeFill(lcd, x, 0, fill, color);
    }
}

int updatePercent(int seconds) {
    constexpr int interval = network_probe::kRefreshIntervalSeconds;
    return (interval - constrain(seconds, 0, interval)) * 100 / interval;
}

uint32_t updateColor(int seconds, bool pulse) {
    return seconds == 0 && !pulse ? kBrandPurple : kLavender;
}

void drawUpdateLabel(lgfx::LGFXBase& lcd, Status status, int seconds) {
    setJapaneseFont(lcd);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::textdatum_t::middle_left);
    lcd.setTextColor(kMutedText);
    if (seconds >= 0) {
        lcd.drawString(seconds == 0 ? "更新中" : "更新", 12, 226);
    } else {
        drawFittedName(lcd, label(status), 12, 226, 142);
    }
}

void updateFooterGauge(lgfx::LGFXBase& lcd, Status status, int before, bool oldPulse, int now, bool pulse) {
    if (before < 0 || now < 0) {
        lcd.fillRect(0, 215, 159, lcd.height() - 215, kBackground);
        drawUpdateLabel(lcd, status, now);
        if (now >= 0) {
            drawFooterGauge(lcd, kUpdateGaugeX, updatePercent(now), updateColor(now, pulse));
        }
        return;
    }
    if ((before == 0) != (now == 0)) {
        lcd.fillRect(12, 215, kUpdateGaugeX - 12, lcd.height() - 215, kBackground);
        drawUpdateLabel(lcd, status, now);
    }
    const int oldFill = gaugeFillWidth(updatePercent(before));
    const int fill = gaugeFillWidth(updatePercent(now));
    const auto color = updateColor(now, pulse);
    if (fill < oldFill) {
        drawGaugeFill(lcd, kUpdateGaugeX, fill, oldFill, kOutline);
    }
    const int start = color == updateColor(before, oldPulse) ? oldFill : 0;
    if (fill > start) {
        drawGaugeFill(lcd, kUpdateGaugeX, start, fill, color);
    }
}

void drawFooter(lgfx::LGFXBase& lcd, Status status, int updateSeconds, bool updatePulse) {
    lcd.fillRect(0, 214, lcd.width(), lcd.height() - 214, kBackground);
    lcd.drawFastHLine(12, 214, 296, kOutline);
    lcd.drawFastVLine(159, 220, 12, kOutline);
    drawUpdateLabel(lcd, status, updateSeconds);
    if (updateSeconds >= 0) {
        drawFooterGauge(lcd, kUpdateGaugeX, updatePercent(updateSeconds), updateColor(updateSeconds, updatePulse));
    }

    const bool adjustingBrightness = adjustment == Adjustment::Brightness;
    const int level = adjustingBrightness ? brightness : volume;
    lcd.setTextColor(adjustingBrightness ? kLavender : kMutedText);
    lcd.drawString(adjustingBrightness ? "輝度" : "音量", 166, 226);
    char details[8];
    snprintf(details, sizeof(details), "%d%%", level);
    lcd.setTextDatum(lgfx::textdatum_t::middle_right);
    lcd.setTextColor(kText);
    lcd.drawString(details, 246, 226);
    drawFooterGauge(lcd, 252, level, kLavender);
}

void render(const instances::Snapshot& data, const instances::Rooms& available, Status status, int updateSeconds,
            bool updatePulse, const char* world, const instances::Friends& friends, bool friendsFresh, unsigned friendIndex,
            time_t clockMinute) {
    lgfx::LGFXBase& lcd = buffered ? static_cast<lgfx::LGFXBase&>(canvas) : M5.Display;
    const bool known = data.people >= 0;
    const uint32_t accent = !data.fresh ? kAmber : data.people > 0 ? kGreen : kLavender;
    char details[40];

    lcd.startWrite();
    lcd.fillScreen(kBackground);
    lcd.setTextDatum(lgfx::textdatum_t::middle_left);
    setJapaneseFont(lcd);
    lcd.setTextSize(1);
    lcd.setTextColor(kText);
    lcd.drawString("XRift Now", 12, 22);
    char clockText[6];
    formatJapanClock(clockText, clockMinute);
    lcd.setFont(&fonts::Font4);
    lcd.setTextDatum(lgfx::textdatum_t::middle_center);
    lcd.drawString(clockText, lcd.width() / 2, 22);
    lcd.setTextDatum(lgfx::textdatum_t::top_left);
    setJapaneseFont(lcd);
    lcd.fillRoundRect(218, 10, 90, 24, 12, kBrandPurple);
    lcd.fillCircle(230, 22, 3, accent);
    lcd.setTextColor(kText);
    lcd.drawString(label(status), 238, 15);

    if (selected) {
        drawRoom(lcd, data, available, world);
    } else {
        drawPresenceCard(lcd);
        lcd.setTextColor(kText);
        lcd.drawString("オンラインフレンド", 24, 49);
        char friendCount[16] = "--";
        if (friendsFresh) {
            snprintf(friendCount, sizeof(friendCount), "%d", friends.count);
        }
        drawPopulation(lcd, friendCount, friendsFresh ? "人" : "", 128,
                       friendsFresh ? kLavender : kMutedText);
        lcd.setTextColor(kMutedText);
        lcd.setTextDatum(lgfx::textdatum_t::top_right);
        if (known) {
            snprintf(details, sizeof(details), "ｲﾝｽﾀﾝｽ %u件", data.occupied);
        } else {
            snprintf(details, sizeof(details), "ｲﾝｽﾀﾝｽ --");
        }
        lcd.drawString(details, 296, 49);
        if (known) {
            snprintf(details, sizeof(details), data.fresh ? "全体 %d人" : "前回 %d人", data.people);
        } else {
            snprintf(details, sizeof(details), "全体 --");
        }
        lcd.drawString(details, 296, 68);
        lcd.setTextDatum(lgfx::textdatum_t::top_left);
        drawTrend(lcd);
        drawFriends(lcd, friends, friendsFresh, friendIndex);
    }

    drawFooter(lcd, status, updateSeconds, updatePulse);
    lcd.endWrite();
    if (buffered) {
        canvas.pushSprite(0, 0);
        M5.Display.waitDMA();
    }
}

void renderStandby(const instances::Snapshot& data, Point position, const instances::Friends& friends,
                   bool friendsFresh, unsigned friendIndex, time_t clockMinute) {
    lgfx::LGFXBase& lcd = buffered ? static_cast<lgfx::LGFXBase&>(canvas) : M5.Display;
    char number[12];
    if (data.people < 0) {
        strcpy(number, "--");
    } else {
        snprintf(number, sizeof(number), "%d", data.people);
    }
    lcd.startWrite();
    lcd.fillScreen(kStandbyBackground);
    lcd.setFont(&fonts::Font4);
    char clockText[6];
    formatJapanClock(clockText, clockMinute);
    lcd.setTextSize(2);
    const int halfWidth = (lcd.textWidth(clockText) + 1) / 2;
    const int x = constrain(position.x, halfWidth + 10, 310 - halfWidth);
    lcd.setTextDatum(lgfx::textdatum_t::middle_center);
    lcd.setTextColor(0xDDD6FE);
    lcd.drawString(clockText, x, position.y - 9);
    setJapaneseFont(lcd);
    lcd.setTextSize(1);
    lcd.setTextColor(data.fresh ? kMutedText : kAmber);
    char population[48];
    if (data.people < 0) {
        strcpy(population, "取得結果待ち");
    } else {
        snprintf(population, sizeof(population), data.fresh ? "%s人が参加中" : "前回 %s人", number);
    }
    lcd.drawString(population, x, position.y + 24);
    if (friendsFresh) {
        char friendsLabel[48];
        snprintf(friendsLabel, sizeof(friendsLabel), "オンラインのフレンド %d人", friends.count);
        const int friendHalfWidth = max(108, (lcd.textWidth(friendsLabel) + 1) / 2);
        const int friendX = constrain(x, friendHalfWidth + 6, 314 - friendHalfWidth);
        lcd.drawString(friendsLabel, friendX, position.y + 44);
        if (friends.namesShown) {
            constexpr int iconSize = friend_icons::kStandbySize;
            constexpr int gap = 6;
            constexpr int maxNameWidth = 216 - iconSize - gap;
            const char* name = friends.names[friendIndex];
            const int nameWidth = min(maxNameWidth, lcd.textWidth(name));
            const int left = friendX - (iconSize + gap + nameWidth) / 2;
            const int y = position.y + 74;
            if (!friend_icons::draw(lcd, friends.iconUrls[friendIndex], left, y - iconSize / 2, iconSize)) {
                lcd.fillCircle(left + iconSize / 2, y, 2, kLavender);
            }
            lcd.setTextDatum(lgfx::textdatum_t::middle_left);
            drawFittedName(lcd, name, left + iconSize + gap, y, maxNameWidth);
        }
    }
    lcd.endWrite();
    if (buffered) {
        canvas.pushSprite(0, 0);
        M5.Display.waitDMA();
    }
}

bool updateButtons() {
    static uint8_t previousKeys = 0;
    static bool initialized = false;
    uint8_t keys;
    if (!byteReady || !port_a::readKeys(keys)) {
        return false;
    }
    const uint8_t pressed = initialized ? keys & ~previousKeys : 0;
    previousKeys = keys;
    initialized = true;

    for (unsigned slot = 0; slot <= instances::kRoomSlots; ++slot) {
        if ((pressed & (1 << slot)) && selected != slot) {
            selected = slot;
            Serial.printf("Instances screen: button=%u\n", selected);
            return true;
        }
    }
    return pressed != 0;
}

void updateLeds(const instances::Snapshot& data, const instances::Rooms& rooms) {
    static uint32_t colors[port_a::kByteLedCount] = {};
    if (!byteReady) {
        return;
    }
    for (unsigned slot = 0; slot < port_a::kByteLedCount; ++slot) {
        uint32_t color = 0;
        if (slot == 8) {
            color = !data.fresh ? 0x202000 : data.people > 0 ? 0x003000 : 0;
        } else if (slot == selected) {
            color = 0x003000;
        } else if (slot == 0 || (data.fresh && slot <= rooms.count)) {
            color = 0x001018;
        }
        if (color != colors[slot] && port_a::setByteLed(slot, color)) {
            colors[slot] = color;
        }
    }
}

bool updateKnob(bool& input, bool wakeOnly) {
    static bool initialized = false;
    static bool wasPressed = false;
    static int16_t previous = 0;
    bool pressed;
    int16_t count;
    if (!encoderReady || !port_a::readEncoder(count, pressed)) {
        return false;
    }
    input = initialized && (count != previous || (pressed && !wasPressed));
    bool changed = false;
    if (!wakeOnly && initialized && pressed && !wasPressed) {
        adjustment = adjustment == Adjustment::Volume ? Adjustment::Brightness : Adjustment::Volume;
        Serial.printf("Encoder adjustment: %s\n", adjustment == Adjustment::Brightness ? "brightness" : "volume");
        changed = true;
    } else if (!wakeOnly && initialized) {
        const int delta = static_cast<int16_t>(count - previous);
        if (adjustment == Adjustment::Brightness) {
            const int next = constrain(brightness + 2 * delta, kMinBrightness, 100);
            if (next != brightness) {
                brightness = next;
                brightnessChangedAt = millis();
                brightnessSavePending = settingsAvailable;
                changed = true;
            }
        } else {
            const int next = constrain(volume + 2 * delta, 0, 100);
            if (next != volume) {
                volume = next;
                M5.Speaker.setVolume(volume * 255 / 100);
                if (!volume) {
                    M5.Speaker.stop();
                }
                changed = true;
            }
        }
    }
    initialized = true;
    wasPressed = pressed;
    previous = count;
    return changed;
}
}

void setup() {
    Serial.begin(115200);
    auto config = M5.config();
    config.internal_mic = false;
    M5.begin(config);
    friend_icons::begin();
    settingsAvailable = settings.begin("presence-live", false);
    if (settingsAvailable) {
        const uint32_t storedQuietHours = settings.getUInt(kQuietHoursKey, 0);
        if (storedQuietHours < kMinutesPerDay * kMinutesPerDay &&
            storedQuietHours / kMinutesPerDay != storedQuietHours % kMinutesPerDay) {
            quietHours = storedQuietHours;
        }
        brightness = constrain(static_cast<int>(settings.getUChar(kBrightnessKey, brightness)),
                               kMinBrightness, 100);
        const auto legacyMode = settings.getBool(kStandbyKey, true) ? StandbyMode::Clock : StandbyMode::Disabled;
        const auto storedMode = settings.getUChar(kStandbyModeKey, static_cast<uint8_t>(legacyMode));
        if (storedMode <= static_cast<uint8_t>(StandbyMode::Sleep)) {
            standbyMode = static_cast<StandbyMode>(storedMode);
        }
    }
    Serial.printf("Standby setting: %s\n", standbyMode == StandbyMode::Sleep ? "sleep" : standbyMode == StandbyMode::Clock ? "clock" : "off");
    M5.Display.setBrightness(brightness * 255 / 100);
    Serial.printf("Display brightness: %d%%\n", brightness);
    if (psramFound()) {
        canvas.setColorDepth(16);
        canvas.setPsram(true);
        buffered = canvas.createSprite(320, 240) != nullptr;
    }
    smoothJapaneseAvailable = smoothJapaneseFont.loadFont(&japaneseFontData);
    Serial.printf("Japanese font: %s\n", smoothJapaneseAvailable ? "Noto Sans JP 16" : "IPA P Gothic 16");
    M5.Speaker.setVolume(volume * 255 / 100);
    if (port_a::begin()) {
        byteReady = port_a::probe(port_a::kByte) && port_a::initByteLeds();
        encoderReady = port_a::probe(port_a::kEncoder);
    }
    Serial.printf("Instances dashboard ready: led=%d encoder=%d framebuffer=%d\n",
                  byteReady, encoderReady, buffered);
    network_probe::restore();
}

void loop() {
    static Status lastStatus = Status::Setup;
    static bool drawn = false;
    static int lastUpdateSeconds = -1;
    static bool lastUpdatePulse = false;
    static unsigned lastArrivals = 0;
    static instances::Snapshot previous;
    static instances::Rooms rooms;
    static instances::Friends friends;
    static uint32_t drawnFriendsAt = 0;
    static bool drawnFriendsFresh = false;
    static unsigned drawnFriendIndex = 0;
    static char previousWorld[81] = {};
    static Standby standby{millis()};
    static Point lastStandbyPosition{};
    static uint32_t lastStandbyFrameAt = 0;
    static time_t lastDrawnMinute = -1;
    static uint32_t drawnIcons = 0;
    static uint32_t displaySleptAt = 0;

    M5.update();
    network_probe::pollUsb(handleSettingsCommand);
    const bool buttonInput = updateButtons();
    bool knobInput = false;
    const bool adjustmentChanged = updateKnob(knobInput, standby.active);
    const auto touch = M5.Touch.getDetail();
    const bool touchInput = touch.wasPressed();
    const bool fontChanged = smoothJapaneseAvailable && !standby.active && touchInput &&
        touch.x >= 12 && touch.x < 110 && touch.y >= 6 && touch.y < 38;
    if (fontChanged) {
        useSmoothJapanese = !useSmoothJapanese;
        Serial.printf("Japanese font: %s\n", useSmoothJapanese ? "Noto Sans JP 16" : "IPA P Gothic 16");
    }
    if (brightnessSavePending && millis() - brightnessChangedAt >= kBrightnessSaveDelayMs) {
        brightnessSavePending = false;
        if (settings.putUChar(kBrightnessKey, brightness) == sizeof(uint8_t)) {
            Serial.printf("Display brightness saved: %d%%\n", brightness);
        } else {
            Serial.println("Display brightness save failed");
        }
    }
    const auto data = instances::snapshot(&rooms);
    const bool reset = previous.people >= 0 && data.people < 0;
    if (reset) {
        sampleCount = 0;
        selected = 0;
    }
    char world[81] = {};
    instances::worldName(selected && selected <= rooms.count ? &rooms.ranked[selected - 1] : nullptr,
                         data.fresh, world);
    const bool worldChanged = strcmp(world, previousWorld) != 0;
    const Status status = network_probe::state();
    const uint32_t now = millis();
    const bool wasDisplayOff = standby.displayOff;
    const bool standbyChanged = standby.update(now, standbyMode, buttonInput || knobInput || touchInput);
    const bool wakingDisplay = wasDisplayOff && !standby.displayOff;
    const int displayLevel = standby.active ? min(kStandbyMaxBrightness, brightness / 2) : brightness;
    if (standbyChanged) {
        if (standby.displayOff) {
            M5.Display.setBrightness(0);
            M5.Display.sleep();
            displaySleptAt = millis();
        } else if (wakingDisplay) {
            const uint32_t elapsed = millis() - displaySleptAt;
            if (elapsed < kLcdSleepTransitionMs) {
                delay(kLcdSleepTransitionMs - elapsed);
            }
            M5.Display.wakeup();
            delay(kLcdSleepTransitionMs);
        } else {
            M5.Display.setBrightness(displayLevel * 255 / 100);
        }
        Serial.printf("Dashboard display: %s\n",
                      standby.displayOff ? "off" : standby.active ? "standby" : "normal");
    } else if (adjustmentChanged) {
        M5.Display.setBrightness(brightness * 255 / 100);
    }
    const bool showUpdateGauge = status == Status::Reachable || status == Status::Checking;
    const int updateSeconds = showUpdateGauge ? network_probe::nextUpdateSeconds() : -1;
    const bool updatePulse = updateSeconds == 0 && (now / 600U) % 2;
    updateLeds(data, rooms);
    const bool received = data.fresh && (!previous.fresh || data.updatedAt != previous.updatedAt);
    const bool lost = previous.fresh && !data.fresh;
    if (received || (lost && !reset)) {
        addSample(received ? data.people : -1);
    }
    instances::friendsSnapshot(friends);
    // The network task can publish a result after the frame's clock was sampled.
    const bool friendsFresh = data.fresh && friends.count >= 0 && millis() - friends.updatedAt < instances::kFriendsFreshMs;
    if (friends.arrivals != lastArrivals) {
        lastArrivals = friends.arrivals;
        if (friendsFresh && volume && !isQuietTime(time(nullptr))) {
            const size_t soundSize = reinterpret_cast<uintptr_t>(arrivalDoorbellEnd)
                                   - reinterpret_cast<uintptr_t>(arrivalDoorbellStart);
            M5.Speaker.playWav(arrivalDoorbellStart, soundSize);
        }
        Serial.println("Online friends: new arrival");
    }
    const unsigned friendIndex = friendsFresh && friends.namesShown ? (now / 5000) % friends.namesShown : 0;
    const uint32_t iconRevision = friend_icons::revision();
    const bool friendsChanged = (friendsFresh && iconRevision != drawnIcons) || drawnFriendsAt != friends.updatedAt ||
        drawnFriendsFresh != friendsFresh || drawnFriendIndex != friendIndex;
    if (selected == 0 || standby.active) {
        drawnIcons = iconRevision;
        drawnFriendsAt = friends.updatedAt;
        drawnFriendsFresh = friendsFresh;
        drawnFriendIndex = friendIndex;
    }
    const time_t wallTime = time(nullptr);
    const time_t clockMinute = wallTime >= network_probe::kClockFloor ? wallTime / 60 : -1;
    if (standby.displayOff) {
        previous = data;
    } else if (standby.active) {
        const Point position = standby.position(now);
        const bool moved = position.x != lastStandbyPosition.x || position.y != lastStandbyPosition.y;
        if (standbyChanged || clockMinute != lastDrawnMinute || friendsChanged ||
            data.people != previous.people || data.fresh != previous.fresh ||
            (moved && now - lastStandbyFrameAt >= kStandbyFrameMs)) {
            renderStandby(data, position, friends, friendsFresh, friendIndex, clockMinute);
            lastDrawnMinute = clockMinute;
            lastStandbyPosition = position;
            lastStandbyFrameAt = now;
        }
        // Track updates even when the count is unchanged to avoid duplicate history samples.
        previous = data;
    } else if (!drawn || standbyChanged || fontChanged || adjustmentChanged || buttonInput || status != lastStatus ||
               clockMinute != lastDrawnMinute || received || lost || reset || worldChanged ||
               (selected == 0 && friendsChanged)) {
        render(data, rooms, status, updateSeconds, updatePulse, world, friends, friendsFresh, friendIndex, clockMinute);
        lastDrawnMinute = clockMinute;
        strcpy(previousWorld, world);
        drawn = true;
        lastStatus = status;
        lastUpdateSeconds = updateSeconds;
        lastUpdatePulse = updatePulse;
        previous = data;
    } else if (updateSeconds != lastUpdateSeconds || updatePulse != lastUpdatePulse) {
        // Timer-only changes leave the gauge frame and adjustment controls intact.
        M5.Display.startWrite();
        updateFooterGauge(M5.Display, status, lastUpdateSeconds, lastUpdatePulse, updateSeconds, updatePulse);
        M5.Display.endWrite();
        lastUpdateSeconds = updateSeconds;
        lastUpdatePulse = updatePulse;
    }
    if (wakingDisplay) {
        M5.Display.setBrightness(displayLevel * 255 / 100);
    }
    delay(15);
}
