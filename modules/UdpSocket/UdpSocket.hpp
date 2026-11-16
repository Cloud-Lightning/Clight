#pragma once

#include <cstddef>
#include <cstdint>
#include <array>
#include <string_view>

#include "Common.hpp"

class UdpSocket {
public:
    UdpSocket() = default;
    ~UdpSocket();

    UdpSocket(const UdpSocket &) = delete;
    UdpSocket &operator=(const UdpSocket &) = delete;

    Status open(std::uint16_t localPort,
                std::uint16_t remotePort,
                const char *remoteIp,
                bool broadcast = true);
    Status bind(std::uint16_t localPort, bool broadcast = true);
    void close();
    bool isOpen() const { return socket_ >= 0; }

    Status write(ByteView data) const;
    Status writeTo(ByteView data, const char *remoteIp, std::uint16_t remotePort) const;
    Status writeTo(ByteView data, const std::array<std::uint8_t, 4> &remoteIp, std::uint16_t remotePort) const;
    Status write(std::string_view text) const
    {
        return write(ByteView(reinterpret_cast<const std::uint8_t *>(text.data()), text.size()));
    }
    Status read(ByteSpan buffer, std::size_t &received, std::uint32_t timeoutMs = 0U) const;
    Status readFrom(ByteSpan buffer,
                    std::size_t &received,
                    std::array<std::uint8_t, 4> &remoteIp,
                    std::uint16_t &remotePort,
                    std::uint32_t timeoutMs = 0U) const;

private:
    int socket_ = -1;
    std::uint32_t remoteAddress_ = 0U;
    std::uint16_t remotePort_ = 0U;
};
