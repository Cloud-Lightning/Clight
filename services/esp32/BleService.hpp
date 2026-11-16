#pragma once

#include <cstdint>

#include "Common.hpp"

struct BleAdvertisingConfig {
    const char *deviceName = "Clight ESP32";
    std::uint16_t appearance = 0U;
};

class BleService {
public:
    using ReceiveCallback = void (*)(ByteView data, void *arg);

    Status init(const char *deviceName = "Clight ESP32");
    Status startAdvertising(const BleAdvertisingConfig &config = {});
    Status addGattService(std::uint16_t uuid16);
    Status onReceive(ReceiveCallback callback, void *arg);
    Status notify(ByteView data);
    Status notify(std::string_view text)
    {
        return notify(ByteView(reinterpret_cast<const std::uint8_t *>(text.data()), text.size()));
    }
    bool available() const;
};
