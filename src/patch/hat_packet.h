#pragma once

// Tangar HAT-protocol support library wrapping core/hat_wire and core/ip_filter.

#include <cstdint>
#include <string>

#include "core/byte_stream.h"
#include "core/hat_wire.h"
#include "core/ip_filter.h"
#include "core/socket_compat.h"

namespace tangar_hat {

using BinaryStream = ::ByteStream;
using Packet = ::ByteStream;
namespace IPFilter = ::IPFilter;

constexpr uint32_t SERR_NOTCREATED = 0xFFFFFFFF;
constexpr int32_t SERR_CONNECTION_LOST = 100;
constexpr int32_t SERR_TIMEOUT = 101;
constexpr int32_t SERR_INCOMPLETE_DATA = 102;

inline void PACKET_XorByKey(uint8_t* data, uint32_t size, uint32_t protover) {
    hat_wire::XorByKey(data, size, protover);
}

inline int32_t SOCK_SendMsg(SOCKET sock, int32_t ver, const uint8_t* msg, size_t len, int32_t timeout) {
    return hat_wire::SendMsg(sock, ver, msg, len, timeout);
}

inline bool SOCK_WaitEvent(SOCKET socket, uint32_t timeout) {
    return hat_wire::WaitEvent(socket, timeout);
}

SOCKET SOCK_Connect(const std::string& address, uint16_t port, const std::string& localaddress, uint16_t localport);
int32_t SOCK_SendPacket(SOCKET socket, Packet& packet, uint32_t protover, bool extended = false);
void SOCK_Destroy(SOCKET socket);

} // namespace tangar_hat
