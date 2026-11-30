#include "friend_icons.h"

#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <atomic>
#include <memory>

#include "instances.h"

// stb_image 2.30, upstream revision 6b5799bae8a1fe3792691ef4b72ae26434c3e799.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_FAILURE_STRINGS
#define STBI_MAX_DIMENSIONS 4096
#define STBI_MALLOC(size) ps_malloc(size)
#define STBI_REALLOC(ptr, size) ps_realloc(ptr, size)
#define STBI_FREE(ptr) free(ptr)
#include "vendor/stb_image.h"

extern const char iconRoots[] asm("_binary_assets_icon_roots_pem_start");

namespace friend_icons {
namespace {
constexpr size_t kMaxImageBytes = 3 * 1024 * 1024;
constexpr unsigned kMaxSide = 4096;
constexpr uint32_t kRetryMs = 5 * 60 * 1000;
constexpr unsigned kSlots = instances::kFriendSlots;
using Pixel = lgfx::bgr888_t;

enum class State { Empty, Pending, Ready, Failed };
struct Entry {
    char url[instances::kIconUrlSize] = {};
    State state = State::Empty;
    uint32_t usedAt = 0;
    uint32_t failedAt = 0;
    Pixel* pixels = nullptr;
};
Entry cache[kSlots];
portMUX_TYPE cacheLock = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t worker = nullptr;
std::atomic<uint32_t> version{0};

class ImageBuffer : public Stream {
public:
    ImageBuffer(uint8_t* bytes, size_t capacity) : bytes(bytes), capacity(capacity) {}
    size_t write(uint8_t byte) override { return write(&byte, 1); }
    size_t write(const uint8_t* data, size_t length) override {
        if (length > capacity - used) {
            setWriteError();
            return 0;
        }
        memcpy(bytes + used, data, length);
        used += length;
        return length;
    }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
    size_t used = 0;

private:
    uint8_t* bytes;
    const size_t capacity;
};

unsigned bigEndian16(const uint8_t* p) {
    return (static_cast<unsigned>(p[0]) << 8) | p[1];
}

unsigned bigEndian32(const uint8_t* p) {
    return (bigEndian16(p) << 16) | bigEndian16(p + 2);
}

bool imageSize(const uint8_t* bytes, size_t length, bool& png, unsigned& width, unsigned& height) {
    static constexpr uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    png = length >= 24 && memcmp(bytes, signature, sizeof(signature)) == 0;
    if (png) {
        if (bigEndian32(bytes + 8) != 13 || memcmp(bytes + 12, "IHDR", 4) != 0) {
            return false;
        }
        width = bigEndian32(bytes + 16);
        height = bigEndian32(bytes + 20);
        return true;
    }

    if (length < 4 || bytes[0] != 0xff || bytes[1] != 0xd8) {
        return false;
    }
    size_t offset = 2;
    while (offset + 4 <= length && bytes[offset] == 0xff) {
        const uint8_t marker = bytes[++offset];
        if (marker == 0xff) {
            continue;
        }
        ++offset;
        if (marker == 0xda || marker == 0xd9) {
            break;
        }
        const unsigned segment = bigEndian16(bytes + offset);
        if (segment < 2 || segment > length - offset) {
            break;
        }
        if ((marker == 0xc0 || marker == 0xc1 || marker == 0xc2) && segment >= 8) {
            height = bigEndian16(bytes + offset + 3);
            width = bigEndian16(bytes + offset + 5);
            return true;
        }
        offset += segment;
    }
    return false;
}

bool decodeFallback(const uint8_t* bytes, size_t length, unsigned width, unsigned height,
                    Pixel* pixels) {
    // Full-image decoding uses more working memory than the primary decoder.
    if (width * height > 512 * 1024) {
        return false;
    }

    int decodedWidth, decodedHeight, channels;
    std::unique_ptr<uint8_t, decltype(&stbi_image_free)> rgb(
        stbi_load_from_memory(bytes, length, &decodedWidth, &decodedHeight, &channels, 3),
        stbi_image_free);
    if (!rgb || decodedWidth != static_cast<int>(width) || decodedHeight != static_cast<int>(height)) {
        return false;
    }

    const unsigned longest = max(width, height);
    const int scaledWidth = max(1U, width * kSize / longest);
    const int scaledHeight = max(1U, height * kSize / longest);
    const int left = (kSize - scaledWidth) / 2;
    const int top = (kSize - scaledHeight) / 2;
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            auto& pixel = pixels[y * kSize + x];
            pixel.r = 0x20;
            pixel.g = 0x34;
            pixel.b = 0x4C;
            if (x >= left && y >= top && x < left + scaledWidth && y < top + scaledHeight) {
                const unsigned sourceX = (x - left) * width / scaledWidth;
                const unsigned sourceY = (y - top) * height / scaledHeight;
                const uint8_t* source = rgb.get() + 3 * (sourceY * width + sourceX);
                pixel.r = source[0];
                pixel.g = source[1];
                pixel.b = source[2];
            }
        }
    }
    return true;
}

bool fetchIcon(WiFiClientSecure& tls, const char* url, Pixel* pixels) {
    HTTPClient http;
    http.setConnectTimeout(2500);
    http.setTimeout(2500);
    if (!http.begin(tls, url)) {
        Serial.println("Friend icon: URL rejected");
        return false;
    }
    const char* responseHeaders[] = {"Content-Type"};
    http.collectHeaders(responseHeaders, 1);
    const int status = http.GET();
    const int contentLength = http.getSize();
    if (status != HTTP_CODE_OK || contentLength > static_cast<int>(kMaxImageBytes)) {
        char error[96] = {};
        const int tlsError = status < 0 ? tls.lastError(error, sizeof(error)) : 0;
        Serial.printf("Friend icon: HTTP %d, bytes=%d, TLS=%d\n", status, http.getSize(), tlsError);
        return false;
    }

    const size_t capacity = contentLength > 0 ? static_cast<size_t>(contentLength) : kMaxImageBytes;
    std::unique_ptr<uint8_t, decltype(&free)> bytes(static_cast<uint8_t*>(ps_malloc(capacity)), free);
    if (!bytes) {
        Serial.println("Friend icon: download buffer unavailable");
        return false;
    }
    ImageBuffer body(bytes.get(), capacity);
    const String type = http.header("Content-Type");
    const int read = http.writeToStream(&body);
    if (read <= 0 || body.getWriteError()) {
        Serial.printf("Friend icon: body read=%d, bytes=%u\n", read, static_cast<unsigned>(body.used));
        return false;
    }
    http.end();

    unsigned width = 0;
    unsigned height = 0;
    bool png;
    if (!imageSize(bytes.get(), body.used, png, width, height) ||
        !width || !height || width > kMaxSide || height > kMaxSide) {
        Serial.printf("Friend icon: unsupported image, type=%.48s, bytes=%u, dimensions=%ux%u\n",
                      type.c_str(), static_cast<unsigned>(body.used), width, height);
        return false;
    }
    Serial.printf("Friend icon: decoding %ux%u (%s)\n", width, height, png ? "PNG" : "JPEG");
    LGFX_Sprite thumbnail;
    thumbnail.setPsram(true);
    thumbnail.setColorDepth(24);
    if (!thumbnail.createSprite(kSize, kSize)) {
        return false;
    }
    thumbnail.fillScreen(0x3A2C52);
    const float scale = static_cast<float>(kSize) / max(width, height);
    const int x = (kSize - static_cast<int>(width * scale)) / 2;
    const int y = (kSize - static_cast<int>(height * scale)) / 2;
    bool decoded = png
        ? thumbnail.drawPng(bytes.get(), body.used, x, y, kSize, kSize, 0, 0, scale, scale)
        : thumbnail.drawJpg(bytes.get(), body.used, x, y, kSize, kSize, 0, 0, scale, scale);
    if (decoded) {
        thumbnail.readRectRGB(0, 0, kSize, kSize, reinterpret_cast<uint8_t*>(pixels));
    } else {
        decoded = decodeFallback(bytes.get(), body.used, width, height, pixels);
        if (decoded) {
            Serial.printf("Friend icon: fallback decoder succeeded (%s)\n", png ? "PNG" : "JPEG");
        }
    }
    Serial.printf("Friend icon: %s, %ux%u (%s)\n",
                  decoded ? "decoded" : "decode failed", width, height, png ? "PNG" : "JPEG");
    return decoded;
}

void loadIcons(void*) {
    WiFiClientSecure tls;
    tls.setCACert(iconRoots);
    tls.setHandshakeTimeout(3);
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (auto& entry : cache) {
            portENTER_CRITICAL(&cacheLock);
            const bool pending = entry.state == State::Pending;
            portEXIT_CRITICAL(&cacheLock);
            if (!pending) {
                continue;
            }
            // Pending entries cannot be evicted or rendered.
            const bool loaded = fetchIcon(tls, entry.url, entry.pixels);
            portENTER_CRITICAL(&cacheLock);
            entry.failedAt = millis();
            entry.state = loaded ? State::Ready : State::Failed;
            portEXIT_CRITICAL(&cacheLock);
            if (loaded) {
                ++version;
            }
        }
    }
}
}

void begin() {
    if (!psramFound()) {
        return;
    }
    auto* storage = static_cast<Pixel*>(ps_malloc(kSlots * kSize * kSize * sizeof(Pixel)));
    if (!storage) {
        return;
    }
    for (unsigned i = 0; i < kSlots; ++i) {
        cache[i].pixels = storage + i * kSize * kSize;
    }
    if (xTaskCreate(loadIcons, "friend-icons", 28672, nullptr, 1, &worker) != pdPASS) {
        free(storage);
    }
}

uint32_t revision() { return version.load(); }

static const Pixel* request(const char* url) {
    if (!worker || strncmp(url, "https://", 8) != 0) {
        return nullptr;
    }

    const Pixel* ready = nullptr;
    bool requested = false;
    const uint32_t now = millis();
    Entry* match = nullptr;
    Entry* oldest = nullptr;
    portENTER_CRITICAL(&cacheLock);
    for (auto& entry : cache) {
        if (strcmp(entry.url, url) == 0) {
            match = &entry;
            break;
        }
        if (entry.state != State::Pending &&
            (!oldest || (oldest->state != State::Empty &&
             (entry.state == State::Empty || now - entry.usedAt > now - oldest->usedAt)))) {
            oldest = &entry;
        }
    }
    if (match) {
        match->usedAt = now;
        if (match->state == State::Ready) {
            ready = match->pixels;
        } else if (match->state == State::Failed && now - match->failedAt >= kRetryMs) {
            match->state = State::Pending;
            requested = true;
        }
    } else if (oldest) {
        strlcpy(oldest->url, url, sizeof(oldest->url));
        oldest->usedAt = now;
        oldest->state = State::Pending;
        requested = true;
    }
    portEXIT_CRITICAL(&cacheLock);

    if (requested) {
        xTaskNotifyGive(worker);
    }
    return ready;
}

void prefetch(const char* url) {
    request(url);
}

bool draw(lgfx::LGFXBase& lcd, const char* url, int x, int y, int size) {
    const Pixel* pixels = request(url);
    if (!pixels) {
        return false;
    }
    // The UI is the only caller that can evict a ready cache entry.
    if (size == kStandbySize) {
        static Pixel small[kStandbySize * kStandbySize];
        for (int row = 0; row < kStandbySize; ++row) {
            for (int col = 0; col < kStandbySize; ++col) {
                small[row * kStandbySize + col] =
                    pixels[(row * kSize / kStandbySize) * kSize + col * kSize / kStandbySize];
            }
        }
        pixels = small;
    } else if (size != kSize) {
        return false;
    }

    // Test pixel centers in doubled coordinates so even diameters stay symmetric.
    // Draw only the pixels within the circle, leaving the screen beneath intact.
    for (int row = 0; row < size; ++row) {
        const int dy = 2 * row + 1 - size;
        int inset = 0;
        int dx = 1 - size;
        while (dx * dx + dy * dy > size * size) {
            ++inset;
            dx += 2;
        }
        lcd.pushImage(x + inset, y + row, size - 2 * inset, 1,
                      pixels + row * size + inset);
    }
    lcd.waitDMA();
    return true;
}
}
