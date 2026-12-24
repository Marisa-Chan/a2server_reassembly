#pragma once

#include <cstddef>
#include <cstdint>

#include "core/byte_stream.h"
#include "core/socket_compat.h"

namespace hat_wire {

constexpr uint32_t kMaxSegmentPayload = 0x8E;
constexpr uint8_t kServerTickPacketId = 0x64;

extern const uint8_t kKey08[0x50];
extern const uint8_t kKey10[0x50];
extern const uint8_t kKey11[0x50];
extern const uint8_t kKey15[0x50];
extern const uint8_t kKey20[0x50];

const uint8_t* GetXorKey(uint32_t protover);
void XorByKey(uint8_t* data, uint32_t size, uint32_t protover);
void CryptPacket(ByteStream& packet, uint32_t protover);

// Sends `msg` framed in <=0x8E-byte XOR chunks terminated by the 5-byte
// {0x64, 0x01, 0x00, 0x00, 0x00} tail.
// Returns 0 on success, -1 on send error, -2 on timeout (when timeout_sec > 0).
int32_t SendMsg(SOCKET sock, int32_t protover, const uint8_t* msg, size_t len, int32_t timeout_sec);

bool WaitEvent(SOCKET sock, uint32_t timeout_ms);
bool RecvExact(SOCKET sock, uint8_t* dst, int32_t total, uint32_t timeout_ms = 1000);

} // namespace hat_wire
