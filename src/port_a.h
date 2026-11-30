#pragma once

#include <Wire.h>

namespace port_a {
constexpr uint8_t kByte = 0x47;
constexpr uint8_t kEncoder = 0x40;
constexpr uint8_t kByteLedCount = 9;

inline bool begin() {
    // U192 samples the bus after 300 ms to choose its bootloader.
    delay(650);
    if (!Wire.begin(2, 1, 100000)) {
        return false;
    }
    Wire.setTimeOut(20);
    return true;
}

inline bool probe(uint8_t address) {
    Wire.beginTransmission(address);
    return Wire.endTransmission() == 0;
}

inline bool writeRegister(uint8_t address, uint8_t reg, const uint8_t* data, size_t size) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(data, size);
    const uint8_t error = Wire.endTransmission();
    if (error) {
        Serial.printf("Write error: addr=%02X reg=%02X code=%u\n", address, reg, error);
    }
    return error == 0;
}

inline bool readRegister(uint8_t address, uint8_t reg, uint8_t* data, size_t size) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    // The official Encoder driver uses a STOP before the read.
    if (Wire.endTransmission(address == kEncoder) != 0 ||
        Wire.requestFrom(address, size) != size) {
        return false;
    }
    for (size_t i = 0; i < size; ++i) {
        data[i] = Wire.read();
    }
    return true;
}

inline bool setByteLed(uint8_t index, uint32_t color) {
    const uint8_t data[] = {uint8_t(color), uint8_t(color >> 8), uint8_t(color >> 16), 0};
    return writeRegister(kByte, 0x20 + index * 4, data, sizeof(data));
}

inline void setEncoderLed(uint8_t index, uint32_t color) {
    const uint8_t data[] = {index, uint8_t(color >> 16), uint8_t(color >> 8), uint8_t(color)};
    writeRegister(kEncoder, 0x30, data, sizeof(data));
}

inline bool initByteLeds() {
    for (uint8_t i = 0; i < kByteLedCount; ++i) {
        if (!setByteLed(i, 0)) {
            return false;
        }
    }
    const uint8_t manualMode = 0;
    return writeRegister(kByte, 0x19, &manualMode, 1);
}

inline bool readKeys(uint8_t& keys) {
    uint8_t raw;
    if (!readRegister(kByte, 0x00, &raw, 1)) {
        return false;
    }
    keys = static_cast<uint8_t>(~raw);  // Touched buttons pull their bits low.
    return true;
}

inline bool readEncoder(int16_t& count, bool& pressed) {
    uint8_t bytes[2];
    uint8_t button;
    if (!readRegister(kEncoder, 0x10, bytes, sizeof(bytes)) ||
        !readRegister(kEncoder, 0x20, &button, 1)) {
        return false;
    }
    count = static_cast<int16_t>(bytes[0] | (bytes[1] << 8));
    pressed = button == 0;
    return true;
}
}  // namespace port_a
