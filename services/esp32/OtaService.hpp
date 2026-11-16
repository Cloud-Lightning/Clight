#pragma once

#include "Common.hpp"

#include <cstddef>
#include <cstdint>

struct OtaStatus {
    bool running = false;
    bool updateReady = false;
    bool failed = false;
    std::uint32_t receivedBytes = 0U;
    std::uint32_t totalBytes = 0U;
    char runningPartition[16] = "";
    char updatePartition[16] = "";
    char message[96] = "idle";
};

class OtaService {
public:
    Status startWebUpdate(std::uint16_t port = 80U);
    OtaStatus status() const;
    Status rebootToUpdatedApp() const;

private:
    Status startServer(std::uint16_t port);
};
