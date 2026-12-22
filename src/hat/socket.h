#ifndef SOCKET_HPP_INCLUDED
#define SOCKET_HPP_INCLUDED

#include <cstdint>
#include <string>
#include "core/socket_compat.h"
#include "packet.h"
#include "serialize.h"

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
int SOCK_SendPacket(SOCKET socket, Packet& packet, uint32_t protover);
int SOCK_ReceivePacket(SOCKET socket, Packet& packet, uint32_t protover);
void SOCK_Destroy(SOCKET socket);
void SOCK_SetBlocking(SOCKET socket, bool blocking);
bool SOCK_WaitEvent(SOCKET socket, uint32_t timeout);

namespace IPFilter
{
    struct IPAddress
    {
        std::string Address;
        uint32_t Addr;
        uint32_t Masked;
        uint32_t Mask;

        void FromString(std::string str);
    };

    struct IPFEntry
    {
        int32_t Action;
        std::string Access;
        std::string UUID;
        IPAddress Address;
    };

    struct IPFFile
    {
        std::vector<IPFEntry> Entries;

        // +1 = explicitly allowed
        // -1 = explicitly blocked
        // 0 = not set in this IPF
        int CheckAddress(std::string addr, std::string& access);
        int CheckUUID(std::string uuid);
        void ReadIPF(std::string string, bool filename = false);
    };
}

#endif // SOCKET_HPP_INCLUDED
