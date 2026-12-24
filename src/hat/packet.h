#ifndef PACKET_HPP_INCLUDED
#define PACKET_HPP_INCLUDED

#include "core/byte_stream.h"
#include "core/hat_wire.h"

using Archive = ByteStream;
typedef ByteStream Packet;

inline constexpr auto& key_08 = hat_wire::kKey08;
inline constexpr auto& key_10 = hat_wire::kKey10;
inline constexpr auto& key_11 = hat_wire::kKey11;
inline constexpr auto& key_15 = hat_wire::kKey15;
inline constexpr auto& key_20 = hat_wire::kKey20;

inline void PACKET_XorByKey(uint8_t* data, uint32_t size, uint32_t protover) {
    hat_wire::XorByKey(data, size, protover);
}

inline void PACKET_Crypt(Packet& packet, uint32_t protover) {
    hat_wire::CryptPacket(packet, protover);
}

#endif // PACKET_HPP_INCLUDED
