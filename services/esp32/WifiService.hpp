#pragma once

#include <cstdint>

#include "Common.hpp"

struct WifiStaConfig {
    const char *ssid = "";
    const char *password = "";
    std::uint32_t timeoutMs = 10000U;
    bool autoReconnect = true;
    bool prefer5g = false;
    bool force5g = false;
    bool force2g = false;
};

struct WifiApConfig {
    const char *ssid = "Clight-ESP32";
    const char *password = "clight1234";
    std::uint8_t channel = 6U;
    std::uint8_t maxConnections = 4U;
    bool hidden = false;
    bool prefer5g = false;
};

struct WifiStatus {
    bool initialized = false;
    bool started = false;
    bool staEnabled = false;
    bool apEnabled = false;
    bool staConnected = false;
    char ip[16] = "0.0.0.0";
    std::int8_t rssi = 0;
    std::uint8_t channel = 0U;
    bool band5g = false;
};

class WifiService {
public:
    Status init();
    Status connectSta(const WifiStaConfig &config);
    Status startAp(const WifiApConfig &config = {});
    Status startStaAp(const WifiStaConfig &staConfig, const WifiApConfig &apConfig = {});
    Status stop();
    WifiStatus status() const;

private:
    Status applyMode(bool sta, bool ap);
};
