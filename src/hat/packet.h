#ifndef PACKET_HPP_INCLUDED
#define PACKET_HPP_INCLUDED

#include "core/byte_stream.h"

using Archive = ByteStream;
typedef ByteStream Packet;

extern const unsigned char key_08[0x50], key_10[0x50], key_11[0x50], key_15[0x50], key_20[0x50];

void PACKET_XorByKey(uint8_t* data, uint32_t size, uint32_t protover);
void PACKET_Crypt(Packet& packet, uint32_t protover);

#endif // PACKET_HPP_INCLUDED
