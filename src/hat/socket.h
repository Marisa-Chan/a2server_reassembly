#ifndef SOCKET_HPP_INCLUDED
#define SOCKET_HPP_INCLUDED

#include <cstdint>
#include <string>
#include "core/hat_wire.h"
#include "core/ip_filter.h"
#include "core/socket_compat.h"
#include "packet.h"

#define SERR_NOTCREATED INVALID_SOCKET
#define SERR_CONNECTION_LOST   100
#define SERR_TIMEOUT           101
#define SERR_INCOMPLETE_DATA   102

struct sockaddr_in;

std::string SOCK_FormatWinSockError(int32_t err);
std::string SOCK_FormatAddr(const sockaddr_in* sa);

SOCKET SOCK_Connect(std::string address, unsigned short port, unsigned short localport,
                    const char* label = "hat", int32_t* wsa_error_out = nullptr);
SOCKET SOCK_Listen(std::string address, unsigned short port,
                   const char* label = "hat", int32_t* wsa_error_out = nullptr);
SOCKET SOCK_Accept(SOCKET listener, sockaddr_in& addr, const char* label = "hat");
int SOCK_SendPacket(SOCKET socket, ByteStream& packet, uint32_t protover);
int SOCK_ReceivePacket(SOCKET socket, ByteStream& packet, uint32_t protover);
void SOCK_Destroy(SOCKET socket);
void SOCK_SetBlocking(SOCKET socket, bool blocking);
inline bool SOCK_WaitEvent(SOCKET socket, uint32_t timeout) {
    return hat_wire::WaitEvent(socket, timeout);
}

#endif // SOCKET_HPP_INCLUDED
