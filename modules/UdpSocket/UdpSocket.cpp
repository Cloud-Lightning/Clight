#include "UdpSocket.hpp"

#include <cerrno>

extern "C" {
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "unistd.h"
}

UdpSocket::~UdpSocket()
{
    close();
}

Status UdpSocket::open(std::uint16_t localPort, std::uint16_t remotePort, const char *remoteIp, bool broadcast)
{
    if ((remoteIp == nullptr) || (localPort == 0U) || (remotePort == 0U)) {
        return Status::Param;
    }
    close();

    socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (socket_ < 0) {
        return Status::Error;
    }

    if (broadcast) {
        int enable = 1;
        static_cast<void>(setsockopt(socket_, SOL_SOCKET, SO_BROADCAST, &enable, sizeof(enable)));
    }

    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_port = htons(localPort);
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(socket_, reinterpret_cast<sockaddr *>(&local), sizeof(local)) < 0) {
        close();
        return Status::Error;
    }

    remoteAddress_ = inet_addr(remoteIp);
    remotePort_ = remotePort;
    return Status::Ok;
}

Status UdpSocket::bind(std::uint16_t localPort, bool broadcast)
{
    if (localPort == 0U) {
        return Status::Param;
    }
    close();

    socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (socket_ < 0) {
        return Status::Error;
    }

    if (broadcast) {
        int enable = 1;
        static_cast<void>(setsockopt(socket_, SOL_SOCKET, SO_BROADCAST, &enable, sizeof(enable)));
    }

    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_port = htons(localPort);
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(socket_, reinterpret_cast<sockaddr *>(&local), sizeof(local)) < 0) {
        close();
        return Status::Error;
    }

    remoteAddress_ = 0U;
    remotePort_ = 0U;
    return Status::Ok;
}

void UdpSocket::close()
{
    if (socket_ >= 0) {
        static_cast<void>(::close(socket_));
        socket_ = -1;
    }
}

Status UdpSocket::write(ByteView data) const
{
    if ((socket_ < 0) || data.empty()) {
        return Status::Param;
    }
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(remotePort_);
    dest.sin_addr.s_addr = remoteAddress_;
    const int sent = sendto(socket_,
                            data.data(),
                            data.size(),
                            0,
                            reinterpret_cast<sockaddr *>(&dest),
                            sizeof(dest));
    return (sent == static_cast<int>(data.size())) ? Status::Ok : Status::Error;
}

Status UdpSocket::writeTo(ByteView data, const char *remoteIp, std::uint16_t remotePort) const
{
    if ((socket_ < 0) || data.empty() || (remoteIp == nullptr) || (remotePort == 0U)) {
        return Status::Param;
    }

    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(remotePort);
    dest.sin_addr.s_addr = inet_addr(remoteIp);
    const int sent = sendto(socket_,
                            data.data(),
                            data.size(),
                            0,
                            reinterpret_cast<sockaddr *>(&dest),
                            sizeof(dest));
    return (sent == static_cast<int>(data.size())) ? Status::Ok : Status::Error;
}

Status UdpSocket::writeTo(ByteView data, const std::array<std::uint8_t, 4> &remoteIp, std::uint16_t remotePort) const
{
    if ((socket_ < 0) || data.empty() || (remotePort == 0U)) {
        return Status::Param;
    }

    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(remotePort);
    std::uint32_t ip = 0U;
    ip |= static_cast<std::uint32_t>(remoteIp[0]);
    ip |= static_cast<std::uint32_t>(remoteIp[1]) << 8U;
    ip |= static_cast<std::uint32_t>(remoteIp[2]) << 16U;
    ip |= static_cast<std::uint32_t>(remoteIp[3]) << 24U;
    dest.sin_addr.s_addr = ip;
    const int sent = sendto(socket_,
                            data.data(),
                            data.size(),
                            0,
                            reinterpret_cast<sockaddr *>(&dest),
                            sizeof(dest));
    return (sent == static_cast<int>(data.size())) ? Status::Ok : Status::Error;
}

Status UdpSocket::read(ByteSpan buffer, std::size_t &received, std::uint32_t timeoutMs) const
{
    received = 0U;
    if ((socket_ < 0) || buffer.empty()) {
        return Status::Param;
    }

    if (timeoutMs > 0U) {
        timeval timeout{};
        timeout.tv_sec = static_cast<long>(timeoutMs / 1000U);
        timeout.tv_usec = static_cast<long>((timeoutMs % 1000U) * 1000U);
        if (setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
            return Status::Error;
        }
    }

    sockaddr_in source{};
    socklen_t sourceLen = sizeof(source);
    const int length = recvfrom(socket_,
                                buffer.data(),
                                buffer.size(),
                                0,
                                reinterpret_cast<sockaddr *>(&source),
                                &sourceLen);
    if (length < 0) {
        return (errno == EWOULDBLOCK || errno == EAGAIN) ? Status::Timeout : Status::Error;
    }
    received = static_cast<std::size_t>(length);
    return Status::Ok;
}

Status UdpSocket::readFrom(ByteSpan buffer,
                           std::size_t &received,
                           std::array<std::uint8_t, 4> &remoteIp,
                           std::uint16_t &remotePort,
                           std::uint32_t timeoutMs) const
{
    received = 0U;
    remoteIp = {};
    remotePort = 0U;
    if ((socket_ < 0) || buffer.empty()) {
        return Status::Param;
    }

    if (timeoutMs > 0U) {
        timeval timeout{};
        timeout.tv_sec = static_cast<long>(timeoutMs / 1000U);
        timeout.tv_usec = static_cast<long>((timeoutMs % 1000U) * 1000U);
        if (setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
            return Status::Error;
        }
    }

    sockaddr_in source{};
    socklen_t sourceLen = sizeof(source);
    const int length = recvfrom(socket_,
                                buffer.data(),
                                buffer.size(),
                                0,
                                reinterpret_cast<sockaddr *>(&source),
                                &sourceLen);
    if (length < 0) {
        return (errno == EWOULDBLOCK || errno == EAGAIN) ? Status::Timeout : Status::Error;
    }
    received = static_cast<std::size_t>(length);
    remotePort = ntohs(source.sin_port);
    const auto ip = static_cast<std::uint32_t>(source.sin_addr.s_addr);
    remoteIp[0] = static_cast<std::uint8_t>(ip & 0xFFU);
    remoteIp[1] = static_cast<std::uint8_t>((ip >> 8U) & 0xFFU);
    remoteIp[2] = static_cast<std::uint8_t>((ip >> 16U) & 0xFFU);
    remoteIp[3] = static_cast<std::uint8_t>((ip >> 24U) & 0xFFU);
    return Status::Ok;
}
