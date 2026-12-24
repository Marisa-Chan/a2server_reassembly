#include "config.h"
#include "socket.h"
#include "core/fs_util.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include "utils.h"

std::string SOCK_FormatWinSockError(int32_t err) {
    return A2FormatSocketError(err);
}

std::string SOCK_FormatAddr(const sockaddr_in* sa) {
    if (sa == nullptr) {
        return "<null>";
    }
    in_addr addr_copy = sa->sin_addr;
    char ip_buf[INET_ADDRSTRLEN] = {};
    const char* ip_str = ::inet_ntop(AF_INET, &addr_copy, ip_buf, sizeof(ip_buf));
    char out[64];
    std::snprintf(out, sizeof(out), "%s:%u",
                  ip_str != nullptr ? ip_str : "<invalid>",
                  static_cast<unsigned int>(ntohs(sa->sin_port)));
    return out;
}

SOCKET SOCK_Connect(std::string addr, unsigned short port, unsigned short localport,
                    const char* label, int32_t* wsa_error_out) {
    const char* tag = (label != nullptr && label[0] != '\0') ? label : "hat";
    if (wsa_error_out != nullptr) {
        *wsa_error_out = 0;
    }

    sockaddr_in local;
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = 0;
    local.sin_port = htons(localport);
    SOCKET out = socket(AF_INET, SOCK_STREAM, 0);
    if (out == INVALID_SOCKET) {
        int32_t err = A2LastSocketError();
        if (wsa_error_out != nullptr) {
            *wsa_error_out = err;
        }
        Printf(LOG_Error, "[tcp:%s] SOCK_Connect: socket(AF_INET, SOCK_STREAM, 0) failed: %s\n",
               tag, SOCK_FormatWinSockError(err).c_str());
        return SERR_NOTCREATED;
    }
    if (bind(out, (sockaddr*)&local, sizeof(local)) != 0) {
        int32_t err = A2LastSocketError();
        if (wsa_error_out != nullptr) {
            *wsa_error_out = err;
        }
        Printf(LOG_Error, "[tcp:%s] SOCK_Connect: bind(%s) (socket=0x%llx) failed: %s\n",
               tag,
               SOCK_FormatAddr(&local).c_str(),
               static_cast<unsigned long long>(out),
               SOCK_FormatWinSockError(err).c_str());
        A2CloseSocket(out);
        return SERR_NOTCREATED;
    }

    sockaddr_in remote;
    memset(&remote, 0, sizeof(remote));
    remote.sin_family = AF_INET;
    remote.sin_port = htons(port);
    if (addr.empty()) {
        Printf(LOG_Error, "[tcp:%s] SOCK_Connect: empty address string (port=%u)\n",
               tag, static_cast<unsigned int>(port));
        remote.sin_addr.s_addr = INADDR_NONE;
    } else {
        remote.sin_addr.s_addr = inet_addr(addr.c_str());
        if (remote.sin_addr.s_addr == INADDR_NONE && addr != "255.255.255.255") {
            Printf(LOG_Error, "[tcp:%s] SOCK_Connect: inet_addr failed for host=\"%s\" (port=%u); sin_addr left as INADDR_NONE\n",
                   tag, addr.c_str(), static_cast<unsigned int>(port));
        }
    }

    if (connect(out, (sockaddr*)&remote, sizeof(remote)) != 0) {
        int32_t err = A2LastSocketError();
        if (wsa_error_out != nullptr) {
            *wsa_error_out = err;
        }
        sockaddr_in local_bound = local;
        socklen_t bound_len = sizeof(local_bound);
        getsockname(out, (sockaddr*)&local_bound, &bound_len);
        Printf(LOG_Error, "[tcp:%s] SOCK_Connect: connect(%s -> %s) (raw_remote=\"%s:%u\", socket=0x%llx) failed: %s\n",
               tag,
               SOCK_FormatAddr(&local_bound).c_str(),
               SOCK_FormatAddr(&remote).c_str(),
               addr.c_str(),
               static_cast<unsigned int>(port),
               static_cast<unsigned long long>(out),
               SOCK_FormatWinSockError(err).c_str());
        A2CloseSocket(out);
        return SERR_NOTCREATED;
    }

    sockaddr_in local_bound = local;
    socklen_t bound_len = sizeof(local_bound);
    getsockname(out, (sockaddr*)&local_bound, &bound_len);
    Printf(LOG_Info, "[tcp:%s] SOCK_Connect: connected %s -> %s (socket=0x%llx)\n",
           tag,
           SOCK_FormatAddr(&local_bound).c_str(),
           SOCK_FormatAddr(&remote).c_str(),
           static_cast<unsigned long long>(out));

    return out;
}

SOCKET SOCK_Listen(std::string addr, unsigned short port,
                   const char* label, int32_t* wsa_error_out) {
    const char* tag = (label != nullptr && label[0] != '\0') ? label : "hat";
    if (wsa_error_out != nullptr) {
        *wsa_error_out = 0;
    }

    sockaddr_in local;
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_port = htons(port);
    if (addr.empty()) {
        Printf(LOG_Error, "[tcp:%s] SOCK_Listen: empty address string (port=%u)\n",
               tag, static_cast<unsigned int>(port));
        local.sin_addr.s_addr = INADDR_NONE;
    } else {
        local.sin_addr.s_addr = inet_addr(addr.c_str());
        if (local.sin_addr.s_addr == INADDR_NONE && addr != "255.255.255.255") {
            Printf(LOG_Error, "[tcp:%s] SOCK_Listen: inet_addr failed for host=\"%s\" (port=%u); sin_addr left as INADDR_NONE\n",
                   tag, addr.c_str(), static_cast<unsigned int>(port));
        }
    }

    SOCKET out = socket(AF_INET, SOCK_STREAM, 0);
    if (out == INVALID_SOCKET) {
        int32_t err = A2LastSocketError();
        if (wsa_error_out != nullptr) {
            *wsa_error_out = err;
        }
        Printf(LOG_Error, "[tcp:%s] SOCK_Listen: socket(AF_INET, SOCK_STREAM, 0) failed: %s\n",
               tag, SOCK_FormatWinSockError(err).c_str());
        return SERR_NOTCREATED;
    }
#ifndef _WIN32
    {
        int reuse = 1;
        setsockopt(out, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    }
#endif
    if (bind(out, (sockaddr*)&local, sizeof(local)) != 0) {
        int32_t err = A2LastSocketError();
        if (wsa_error_out != nullptr) {
            *wsa_error_out = err;
        }
        Printf(LOG_Error, "[tcp:%s] SOCK_Listen: bind(%s) (raw=\"%s:%u\", socket=0x%llx) failed: %s\n",
               tag,
               SOCK_FormatAddr(&local).c_str(),
               addr.c_str(),
               static_cast<unsigned int>(port),
               static_cast<unsigned long long>(out),
               SOCK_FormatWinSockError(err).c_str());
        A2CloseSocket(out);
        return SERR_NOTCREATED;
    }
    if (listen(out, Config::AcceptBacklog) != 0) {
        int32_t err = A2LastSocketError();
        if (wsa_error_out != nullptr) {
            *wsa_error_out = err;
        }
        Printf(LOG_Error, "[tcp:%s] SOCK_Listen: listen(%s, backlog=%u, socket=0x%llx) failed: %s\n",
               tag,
               SOCK_FormatAddr(&local).c_str(),
               Config::AcceptBacklog,
               static_cast<unsigned long long>(out),
               SOCK_FormatWinSockError(err).c_str());
        A2CloseSocket(out);
        return SERR_NOTCREATED;
    }

    sockaddr_in bound = local;
    socklen_t bound_len = sizeof(bound);
    getsockname(out, (sockaddr*)&bound, &bound_len);
    Printf(LOG_Info, "[tcp:%s] SOCK_Listen: listening on %s (socket=0x%llx, backlog=%u)\n",
           tag,
           SOCK_FormatAddr(&bound).c_str(),
           static_cast<unsigned long long>(out),
           Config::AcceptBacklog);

    return out;
}

SOCKET SOCK_Accept(SOCKET listener, sockaddr_in& addr, const char* label) {
    const char* tag = (label != nullptr && label[0] != '\0') ? label : "hat";
    socklen_t fromlen = sizeof(addr);
    SOCKET client = accept(listener, (sockaddr*)&addr, &fromlen);
    if (client == INVALID_SOCKET) {
        int32_t err = A2LastSocketError();
        Printf(LOG_Error, "[tcp:%s] SOCK_Accept: accept(listener=0x%llx) failed: %s\n",
               tag,
               static_cast<unsigned long long>(listener),
               SOCK_FormatWinSockError(err).c_str());
        return SERR_NOTCREATED;
    }

    sockaddr_in local_bound = {};
    socklen_t bound_len = sizeof(local_bound);
    if (getsockname(client, (sockaddr*)&local_bound, &bound_len) == 0) {
        Printf(LOG_Trivial, "[tcp:%s] SOCK_Accept: accepted %s -> %s (socket=0x%llx, listener=0x%llx)\n",
               tag,
               SOCK_FormatAddr(&addr).c_str(),
               SOCK_FormatAddr(&local_bound).c_str(),
               static_cast<unsigned long long>(client),
               static_cast<unsigned long long>(listener));
    } else {
        Printf(LOG_Trivial, "[tcp:%s] SOCK_Accept: accepted %s (socket=0x%llx, listener=0x%llx)\n",
               tag,
               SOCK_FormatAddr(&addr).c_str(),
               static_cast<unsigned long long>(client),
               static_cast<unsigned long long>(listener));
    }

    return client;
}

int SOCK_SendPacket(SOCKET socket, ByteStream& packet, uint32_t protover)
{
    const std::vector<uint8_t>& buf = packet.GetBuffer();
    int32_t ret_code = hat_wire::SendMsg(socket, static_cast<int32_t>(protover),
                                         buf.data(), buf.size(), Config::SendTimeout);
    if (ret_code == -2) {
        return SERR_TIMEOUT;
    }
    if (ret_code == -1) {
        return SERR_CONNECTION_LOST;
    }
    return 0;
}

int SOCK_ReceivePacket(SOCKET socket, ByteStream& packet, uint32_t protover)
{
    packet.Reset();
    uint32_t origin = 0xFFFFFFFFu;

    while(!(origin & 0xFFFF0000u) || origin == 0xFFFFFFFFu)
    {
        uint32_t _siz = 0;
        uint32_t _org = 0;
        if(!SOCK_WaitEvent(socket, 0) && origin == 0xFFFFFFFFu) return SERR_TIMEOUT;
        else if(origin != 0xFFFFFFFFu) return SERR_INCOMPLETE_DATA;
        int headersize = recv(socket, (char*)&_siz, 4, 0); // receive packet length
        if(headersize != 4) return SERR_CONNECTION_LOST;
        if(!SOCK_WaitEvent(socket, 0)) return SERR_CONNECTION_LOST;
        headersize = recv(socket, (char*)&_org, 4, 0); // receive packet origin
        if(headersize != 4) return SERR_CONNECTION_LOST;
        if(_siz > 0xFFu || !_siz) return SERR_CONNECTION_LOST;
        std::vector<unsigned char> data(_siz, 0);
        if(!SOCK_WaitEvent(socket, 0)) return SERR_CONNECTION_LOST;
        int packetsize = recv(socket, (char*)data.data(), _siz, 0);
        if(packetsize != (int)_siz)
        {
            packet.Reset();
            return SERR_CONNECTION_LOST;
        }
        origin = _org;
        PACKET_XorByKey(data.data(), _siz, protover);
        packet.AppendData((uint8_t*)data.data(), _siz);
    }
    packet.ResetPosition();
    return 0;
}

void SOCK_Destroy(SOCKET socket)
{
    A2CloseSocket(socket);
}

void SOCK_SetBlocking(SOCKET socket, bool /*blocking*/)
{
    A2SetNonBlocking(socket, true);
}
