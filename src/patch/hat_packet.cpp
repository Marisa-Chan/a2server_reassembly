// Tangar HAT-protocol connection & packet send helpers (wire framing, XOR keys,
// WaitEvent, RecvExact, and IPFilter live in core/hat_wire and core/ip_filter).

#include "hat_packet.h"

#include "netlog.h"

#include <cstring>
#include <vector>

namespace tangar_hat {

SOCKET SOCK_Connect(const std::string& address, uint16_t port, const std::string& localaddress, uint16_t localport) {
    sockaddr_in local;
    std::memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = inet_addr(localaddress.c_str());
    local.sin_port = htons(localport);
    SOCKET out = socket(AF_INET, SOCK_STREAM, 0);
    if (out == INVALID_SOCKET) {
        return SERR_NOTCREATED;
    }
    if (bind(out, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
        A2CloseSocket(out);
        return SERR_NOTCREATED;
    }

    sockaddr_in remote;
    std::memset(&remote, 0, sizeof(remote));
    remote.sin_family = AF_INET;
    remote.sin_addr.s_addr = inet_addr(address.c_str());
    if (remote.sin_addr.s_addr == INADDR_NONE) {
        hostent* host = gethostbyname(address.c_str());
        if (host == nullptr) {
            A2CloseSocket(out);
            return SERR_NOTCREATED;
        }
        remote.sin_addr.s_addr = *reinterpret_cast<uint32_t*>(host->h_addr);
    }
    remote.sin_port = htons(port);
    if (connect(out, reinterpret_cast<sockaddr*>(&remote), sizeof(remote)) != 0) {
        A2CloseSocket(out);
        return SERR_NOTCREATED;
    }

    return out;
}

int32_t SOCK_SendPacket(SOCKET socket, ByteStream& packet, uint32_t protover, bool extended) {
    if (!extended) {
        if (packet.GetLength() == 0) {
            return 0;
        }
        const std::vector<uint8_t>& tbuf = packet.GetBuffer();
        uint32_t size = packet.GetLength();

#ifdef A2CLIENT
        netlog::hex("C->HATc", tbuf.data(), size, "msg id=0x%02X", tbuf[0]);
#else
        netlog::hex("SRV->HATc", tbuf.data(), size, "msg id=0x%02X", tbuf[0]);
#endif

        int32_t ret_code = hat_wire::SendMsg(socket, static_cast<int32_t>(protover), tbuf.data(), size, 1);
        if (ret_code == -2) {
            return SERR_TIMEOUT;
        }
        if (ret_code == -1) {
            return SERR_CONNECTION_LOST;
        }
        return 0;
    } else {
        uint32_t size = packet.GetLength();
        const std::vector<uint8_t>& tbuf = packet.GetBuffer();
        std::vector<uint8_t> data(size + 8);
        std::memcpy(data.data(), &size, 4);
        uint32_t magic = 0x80100000u;
        std::memcpy(data.data() + 4, &magic, 4);
        if (size > 0) {
            std::memcpy(data.data() + 8, tbuf.data(), size);
        }

        netlog::hex("EXT-OUT", data.data(), size + 8, "msg id=0x%02X", size > 8 ? data[8] : 0);

        int ret_code = send(socket, reinterpret_cast<const char*>(data.data()), static_cast<int>(size + 8), kA2SendFlags);
        if (ret_code == -1) {
            return SERR_CONNECTION_LOST;
        }
        return 0;
    }
}

void SOCK_Destroy(SOCKET socket) {
    A2CloseSocket(socket);
}

} // namespace tangar_hat
