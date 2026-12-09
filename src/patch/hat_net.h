#pragma once

// Tangar HAT control-connection layer, ported from srvmgr/protolayer_hat.
// {h,cpp}. The server maintains one outbound connection to the HAT master
// (address from server.cfg [network]/HatAddress): it authenticates, pushes
// periodic server-info updates, and receives broadcasts / mute orders /
// screenshot notifications.

#include <cstdint>
#include <string>

#include "hat_packet.h"

namespace tangar_hat {

namespace hat_ctrl_cmd {
enum : uint8_t {
    auth            = 0x10,
    shutdown        = 0x11,
    update_info     = 0x12,
    broadcast       = 0x13,
    unlock_login    = 0x14,
    recv_broadcast  = 0x63,
    recv_screenshot = 0x64,
    recv_mute       = 0x65,
};
} // namespace hat_ctrl_cmd

struct ServerInfo {
    uint32_t PlayerCount = 0;
    uint32_t MapLevel = 0;
    std::string MapName;
    uint32_t GameMode = 0;
    uint32_t MapSize = 0;
};

struct HatControlState {
    std::string HatAddr;
    uint16_t HatPort = 0;
    std::string ControlAddr;
    uint16_t ControlPort = 0;
    SOCKET Socket = 0;
    bool Connected = false;
    uint32_t LastReconnect = 0;
    PacketReceiver Receiver;
    bool HaveInfo = false;
    ServerInfo Info;
    bool ShuttingDown = false;
    uint32_t LastUpdate = 0;
};

// Read HatAddress/HatAddress2 from the parsed server config into the
// connection targets (Net_HatPrepare in the manager).
void NetHatPrepare();

// Connection lifecycle.
bool NetHatInit();
bool NetHatProcess();
void NetHatShutdown();

// One pump call per server tick (Net_RegularProc): process + reconnect.
void NetRegularProc();

// Outbound commands.
bool NetCmdHatAuth();
bool NetCmdShutdown();
bool NetCmdUpdateInfo();
bool NetCmdBroadcast(const std::string& what);
bool NetCmdUnlockLogin(const std::string& login);

// Lobby-info update hook equivalent (imp_UpdateInfo): snapshot then send.
void NetHatUpdateInfo(uint8_t player_count, const char* name, uint8_t level, uint8_t type, uint8_t size);

// Game-socket extended-packet framing hooks (srvmgr send0 / recv0):
// FlushEnqueuedPackets drains PlayerInfo::EnqueuedPackets as 0x80100000 frames
// before normal game sends; RecvServerFramed demultiplexes incoming 0x80100000
// manager frames from normal 8-byte-headed game packets (returns -2 when an
// extended packet was consumed and no trailing packet is immediately queued).
void FlushEnqueuedPackets(SOCKET s);
int RecvServerFramed(SOCKET s, char* buf, int len, int flags);

// Game-socket lifecycle hooks (srvmgr accept0 @ 5BB6AE / closesocket0 @ 5BB6A8):
// AcceptServerSocket enforces IP ban rules (ban.ip / g_ServerConfig.banned_ips)
// and optional SRV_LOG client tracking; CloseServerSocket cleans up tracked
// socket state before closing the descriptor.
SOCKET AcceptServerSocket(SOCKET s, sockaddr* addr, int* addrlen);
int CloseServerSocket(SOCKET s);

} // namespace tangar_hat
