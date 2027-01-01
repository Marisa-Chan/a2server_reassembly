#pragma once

// Tangar HAT control channel, multiplexed over the main HAT TCP connection
// via HAT_CONTROL (0xE3) PacketData envelopes: authenticates server
// capabilities, pushes periodic detailed server-info updates, and receives
// broadcasts / mute orders / screenshot notifications.

#include <cstdint>
#include <string>

#include "hat_packet.h"

namespace tangar_hat {

namespace hat_ctrl_cmd {
enum : uint8_t {
    auth                 = 0x10,
    shutdown             = 0x11,
    update_info          = 0x12,
    broadcast            = 0x13,
    unlock_login         = 0x14,
    campaign_load_req    = 0x20,
    campaign_save_req    = 0x21,
    campaign_set_mission = 0x22,
    campaign_reset_req   = 0x23,
    campaign_claim_owner = 0x24,
    recv_broadcast       = 0x63,
    recv_screenshot      = 0x64,
    recv_mute            = 0x65,
    recv_campaign_state  = 0x70,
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
    bool Connected = false;
    bool HaveInfo = false;
    ServerInfo Info;
    bool ShuttingDown = false;
    uint32_t LastUpdate = 0;
};

// Reset control channel state before connecting to HAT.
void NetHatPrepare();

// Main HAT connection lifecycle callbacks.
void NetHatOnConnected();
void NetHatOnDisconnected();
void NetHatShutdown();

// Handle an incoming HAT_CONTROL (0xE3) payload received over hat_connector.
void NetHatHandleControlPacket(const uint8_t* data, uint32_t size);

// One pump call per server tick (Net_RegularProc): periodic detailed info push.
void NetRegularProc();

// Outbound commands.
bool NetCmdHatAuth();
bool NetCmdShutdown();
bool NetCmdUpdateInfo();
bool NetCmdBroadcast(const std::string& what);
bool NetCmdUnlockLogin(const std::string& login);
bool NetCmdCampaignLoad();
bool NetCmdCampaignSave(int32_t status, bool include_live_snapshots);
bool NetCmdCampaignSetInMission(bool in_mission);
bool NetCmdCampaignReset(int32_t archive_status);
bool NetCmdCampaignClaimOwner(uint32_t campaign_id, const std::string& owner_login);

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
SOCKET AcceptServerSocket(SOCKET s, sockaddr* addr, socklen_t* addrlen);
int CloseServerSocket(SOCKET s);

} // namespace tangar_hat
