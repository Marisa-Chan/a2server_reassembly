// Ported from srvmgr/protolayer_hat.cpp. Map/player field mapping:
// map width/height = MapStuff_Instance->map_width/map_height (+0x50000/+0x50004),
// map time = g_Server->map_elapsed_time2 (+0x254)/1000, player id1 = hat_char_id1,
// id2 = flags, login = Player::login, IP = NetClientPeer::buf (the join-time address).

#include "hat_net.h"
#include "../core/dir_finder.h"

#include <ctime>
#include <mutex>
#include <windows.h>

#include "config_new.h"
#include "flags.h"
#include "netlog.h"
#include "player_info.h"
#include "screenshots.h"
#include "tangar_log.h"
#include "../core/parse_util.h"

#include "../director.h"
#include "../game_app.h"
#include "../map_stuff.h"
#include "../net.h"
#include "../player.h"
#include "../players_list.h"
#include "../server.h"
#include "../unit.h"
#include "core/time_util.h"

namespace tangar_hat {

// ------------------------------------------------------------- outbound cmds

bool NetCmdHatAuth() {
    HatControlState& hc = g_Director->hat_ctrl;
    Packet pack;
    pack.WriteUInt8(hat_ctrl_cmd::auth);
    pack.WriteUInt32(g_Director->config.ServerCaps);

    return SOCK_SendPacket(hc.Socket, pack, g_Director->config.ProtocolVersion) == 0;
}

bool NetCmdShutdown() {
    HatControlState& hc = g_Director->hat_ctrl;
    hc.ShuttingDown = true;

    Packet pack;
    pack.WriteUInt8(hat_ctrl_cmd::shutdown);

    if (SOCK_SendPacket(hc.Socket, pack, g_Director->config.ProtocolVersion) != 0) {
        hc.Connected = false;
        return false;
    }
    return true;
}

bool NetCmdUpdateInfo() {
    HatControlState& hc = g_Director->hat_ctrl;
    if (g_Director->config.ServerCaps & SVC_DETAILED_INFO) {
        Packet pack;
        pack.WriteUInt8(hat_ctrl_cmd::update_info);
        // base information
        if (hc.Info.PlayerCount == 0xFF && hc.Info.MapLevel == 0xFF &&
            hc.Info.GameMode == 0xFF && hc.Info.MapSize == 0xFF) { // shutdown
            return NetCmdShutdown();
        }

        pack.WriteUInt32(hc.Info.GameMode);
        pack.WriteString(hc.Info.MapName);
        pack.WriteUInt8((uint8_t)hc.Info.MapLevel);

        uint32_t p_mapwidth = g_Director->map != nullptr ? (uint32_t)g_Director->map->map_width : 0;
        uint32_t p_mapheight = g_Director->map != nullptr ? (uint32_t)g_Director->map->map_height : 0;
        uint32_t p_maptime = g_Director->server != nullptr ? (uint32_t)g_Director->server->map_elapsed_time2 / 1000 : 0;
        pack.WriteUInt32(p_mapwidth - 16);  // Map Width
        pack.WriteUInt32(p_mapheight - 16); // Map Height
        pack.WriteUInt32(p_maptime);        // Map Time
        pack.WriteUInt32(g_Director->config.ServerFlags);

        // non-AI player roster
        std::vector<Player*> tmp_players;
        for (auto pos = g_Director->players->list.begin(); pos != g_Director->players->list.end();) {
            Player* player = *pos++;
            if (player != nullptr && player->is_ai == 0) {
                tmp_players.push_back(player);
            }
        }

        pack.WriteUInt32((uint32_t)tmp_players.size());
        for (Player* player : tmp_players) {
            const char* player_nickname = player->name.c_str();
            const char* player_login = player->login.c_str();
            uint32_t player_id1 = player->hat_player_id;
            uint32_t player_id2 = player->flags;
            pack.WriteString(player_nickname);
            pack.WriteString(player_login != nullptr ? player_login : "");
            pack.WriteUInt32(player_id1);
            pack.WriteUInt32(player_id2);
            NetClientPeer* vd = g_Director->net_main.GetClientByPlayerID(player->player_id);
            bool player_connected = (vd != nullptr);
            pack.WriteUInt8(player_connected ? 1 : 0);
            if (player->is_ai != 0 || !player_connected) { // AI or disconnected
                pack.WriteString("");
            } else {
                pack.WriteString((const char*)vd->buf);
            }
        }

        // send the logins to return
        std::vector<std::string> logins;
        std::string mask = g_Director->config.ChrBase;
        mask += "*";
        for (const DirEntry& entry : FindMatchingFiles(mask)) {
            if (entry.filename.find('.') != std::string::npos) {
                continue;
            }
            logins.push_back(entry.filename);
        }

        pack.WriteUInt32((uint32_t)logins.size());
        for (const std::string& login : logins) {
            pack.WriteString(login);
        }

        return SOCK_SendPacket(hc.Socket, pack, g_Director->config.ProtocolVersion) == 0;
    } else {
        Packet pack;
        pack.WriteUInt8(HAT_LOBBY_INFO);
        pack.WriteUInt8((uint8_t)hc.Info.PlayerCount);
        pack.WriteUInt8((uint8_t)hc.Info.MapLevel);
        pack.WriteUInt8((uint8_t)hc.Info.GameMode);
        pack.WriteUInt8((uint8_t)hc.Info.MapSize);
        pack.WriteString(hc.Info.MapName);

        return SOCK_SendPacket(hc.Socket, pack, g_Director->config.ProtocolVersion) == 0;
    }
}

bool NetCmdBroadcast(const std::string& what) {
    HatControlState& hc = g_Director->hat_ctrl;
    Packet pack;
    pack.WriteUInt8(hat_ctrl_cmd::broadcast);
    pack.WriteString(what);

    if (SOCK_SendPacket(hc.Socket, pack, g_Director->config.ProtocolVersion) != 0) {
        hc.Connected = false;
        return false;
    }
    return true;
}

bool NetCmdUnlockLogin(const std::string& login) {
    HatControlState& hc = g_Director->hat_ctrl;
    Packet pack;
    pack.WriteUInt8(hat_ctrl_cmd::unlock_login);
    pack.WriteString(login);

    return SOCK_SendPacket(hc.Socket, pack, g_Director->config.ProtocolVersion) == 0;
}

// --------------------------------------------------------- connection control

void NetHatPrepare() {
    HatControlState& hc = g_Director->hat_ctrl;
    // HatAddress2 ([network]/ipaddress2): the control connection binds a
    // local port of (its port + 1000) and connects to HatAddress.
    std::string dadr(g_Director->server_config.ip_address2.c_str());
    std::vector<std::string> ipd = Explode(dadr, ":");
    if (ipd.size() > 0) {
        hc.ControlAddr = ipd[0];
    }
    if (ipd.size() == 2) {
        hc.ControlPort = (uint16_t)(StrToUInt(ipd[1]) + 1000);
    }

    std::string dadd(g_Director->server_config.hat_address.c_str());
    ipd = Explode(dadd, ":");
    if (ipd.size() > 0) {
        hc.HatAddr = ipd[0];
    }
    if (ipd.size() == 2) {
        hc.HatPort = (uint16_t)StrToUInt(ipd[1]);
    }

    hc.ShuttingDown = false;
    hc.LastReconnect = 0;
}

bool NetHatInit() {
    HatControlState& hc = g_Director->hat_ctrl;
    if (hc.ControlPort == 0 && hc.ControlAddr.empty()) {
        return false;
    }
    if (hc.ShuttingDown) {
        return false;
    }

    hc.Socket = SOCK_Connect(hc.HatAddr, hc.HatPort, hc.ControlAddr, hc.ControlPort);
    if (hc.Socket == SERR_NOTCREATED) {
        NetHatShutdown();
        return false;
    }

    hc.Connected = true;
    hc.Receiver.Connect(hc.Socket);
    hc.LastUpdate = GetTicksMs();
    netlog::logf("EVT", "hat control layer connected (socket=%llx)",
                 (unsigned long long)hc.Socket);

    if (!NetCmdHatAuth()) {
        NetHatShutdown();
        Printf("Warning: control connection to hat failed (disconnected).");
        return false;
    }

    Printf("Control connection to hat established.");

    if (hc.HaveInfo) {
        if (!NetCmdUpdateInfo()) {
            hc.Connected = false;
        }
        hc.LastUpdate = GetTicksMs();
    }

    return true;
}

bool NetHatProcess() {
    HatControlState& hc = g_Director->hat_ctrl;
    if (hc.ShuttingDown) {
        return false;
    }
    if (!hc.Connected) {
        return false;
    }
    if (!hc.Receiver.Receive(g_Director->config.ProtocolVersion)) {
        return false;
    }

    if (GetTicksMs() - hc.LastUpdate > 15000 && hc.HaveInfo) {
        if (!NetCmdUpdateInfo()) {
            hc.Connected = false;
        }
        hc.LastUpdate = GetTicksMs();
    }

    Packet pack;
    while (hc.Receiver.GetPacket(pack)) {
        uint8_t packet_id = pack.ReadUInt8();

        switch (packet_id) {
            case hat_ctrl_cmd::recv_broadcast: { // broadcast from hat
                std::string message = pack.ReadString();
                PrintfChat("%s", message.c_str());
                g_Director->net_main.AnnouncePlayerName(message.c_str(), nullptr);
                break;
            }
            case hat_ctrl_cmd::recv_screenshot: { // screenshot information
                std::string login = pack.ReadString();
                pack.ReadUInt8(); // ????
                uint32_t uid = pack.ReadUInt32();
                bool done = pack.ReadUInt8() != 0;
                std::string url = pack.ReadString();
                ClientScreenshot* cs = ClientScreenshot_FindByUID(uid);
                if (cs == nullptr) {
                    if (done) {
                        if (!url.empty()) {
                            Printf("screenshot: %s: Comeback transmission succeeded (saved to %s).", login.c_str(), url.c_str());
                        } else {
                            Printf("screenshot: %s: Comeback transmission failed.", login.c_str());
                        }
                    } else {
                        Printf("screenshot: %s: Comeback transmission initiated.", login.c_str());
                    }
                } else if (cs->SourcePlayer != nullptr) {
                    std::string msg;
                    if (done) {
                        if (!url.empty()) {
                            msg = StrFormat("screenshot: %s: Transmission succeeded (saved to %s).", login.c_str(), url.c_str());
                        } else {
                            msg = StrFormat("screenshot: %s: Transmission failed.", login.c_str());
                        }
                    } else {
                        msg = StrFormat("screenshot: %s: Transmission initiated.", login.c_str());
                    }
                    g_Director->net_main.AnnouncePlayerName(msg, cs->SourcePlayer);
                } else {
                    if (done) {
                        if (!url.empty()) {
                            Printf("screenshot: %s: Transmission succeeded (saved to %s).", login.c_str(), url.c_str());
                        } else {
                            Printf("screenshot: %s: Transmission failed.", login.c_str());
                        }
                    } else {
                        Printf("screenshot: %s: Transmission initiated.", login.c_str());
                    }
                }
                if (done) {
                    ClientScreenshot_Drop(uid);
                }
                break;
            }
            case hat_ctrl_cmd::recv_mute: { // mute player packet
                std::string login = pack.ReadString();
                time_t unmutedate = pack.ReadUInt32();
                struct tm parsedTime;
                localtime_s(&parsedTime, &unmutedate);
                Player* player = nullptr;
                for (Player* p : g_Director->players->list) {
                    if (p != nullptr && p->is_ai == 0 && p->login.compare(login.c_str()) == 0) {
                        player = p;
                        break;
                    }
                }
                PlayerInfo* pi = player != nullptr ? PI_Get(player) : nullptr;
                if (pi != nullptr) {
                    pi->UnmuteDate = (uint32_t)unmutedate;
                    Printf("Player %s (login %s) should be muted until %02d.%02d.%04d %02d:%02d:%02d.",
                           player->name.c_str(), login.c_str(), parsedTime.tm_mday, parsedTime.tm_mon + 1,
                           parsedTime.tm_year + 1900, parsedTime.tm_hour, parsedTime.tm_min, parsedTime.tm_sec);
                }
                break;
            }
            default:
                break;
        }
    }

    return true;
}

void NetHatShutdown() {
    HatControlState& hc = g_Director->hat_ctrl;
    if (hc.Connected && hc.Socket == 0) {
        return;
    }
    if (hc.Socket != 0) {
        netlog::logf("EVT", "hat control layer closed (socket=%llx)",
                     (unsigned long long)hc.Socket);
        // Send RST on close so the fixed ControlPort (port+1000) does not enter
        // TIME_WAIT and block immediate rebind after a map-change restart.
        linger lngr;
        lngr.l_onoff = 1;
        lngr.l_linger = 0;
        setsockopt(hc.Socket, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&lngr), sizeof(lngr));
        SOCK_Destroy(hc.Socket);
    }
    hc.Socket = 0;
    hc.Connected = false;
}

void NetRegularProc() {
    HatControlState& hc = g_Director->hat_ctrl;
    if (hc.ControlPort != 0 && !hc.ControlAddr.empty() && !hc.ShuttingDown) {
        if (!NetHatProcess() && (GetTicksMs() - hc.LastReconnect > 5000)) {
            NetHatShutdown();
            NetHatInit(); // reconnect
            hc.LastReconnect = GetTicksMs();
        }
    }
}

void NetHatUpdateInfo(uint8_t player_count, const char* name, uint8_t level, uint8_t type, uint8_t size) {
    HatControlState& hc = g_Director->hat_ctrl;
    hc.Info.PlayerCount = player_count;
    hc.Info.MapLevel = level;
    hc.Info.MapName = name;
    hc.Info.GameMode = type;
    hc.Info.MapSize = size;
    hc.HaveInfo = true;

    if (!NetCmdUpdateInfo()) {
        hc.Connected = false;
    }
}

namespace {

bool RecvExactServer(SOCKET s, uint8_t* dst, int32_t total) {
    int32_t got = 0;
    while (got < total) {
        int r = recv(s, reinterpret_cast<char*>(dst + got), total - got, 0);
        if (r > 0) {
            got += r;
            continue;
        }
        if (r == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
            if (!SOCK_WaitEvent(s, 1000)) {
                return false;
            }
            continue;
        }
        return false;
    }
    return true;
}

// Ported from srvmgr/srvmgr_new.cpp:209 (Sv_ProcessClientPacket).
bool ProcessClientExtendedPacket(int16_t player_id, Packet& pack) {
    (void)pack;
    if (player_id == -1) {
        return true; // hat
    }
    return true;
}

} // namespace

// Ported from srvmgr/srvmgr.cpp:2475 (send0).
void FlushEnqueuedPackets(SOCKET s) {
    if (g_Director->ll_driver.connection_sockets == nullptr || g_Director->players == nullptr) {
        return;
    }

    for (uint32_t i = 0; i < g_Director->ll_driver.max_connections; i++) {
        A2NetSock* conn = g_Director->ll_driver.connection_sockets + i;
        if (conn->is_in_use == 0 || conn->socket != s || conn->manager == nullptr) {
            continue;
        }

        uint16_t player_id = conn->manager->player_id;
        if (player_id == 0) {
            break;
        }

        Player* player = g_Director->players->FindById(player_id);
        PlayerInfo* pi = PI_Get(player);
        if (pi != nullptr && !pi->EnqueuedPackets.empty()) {
            for (Packet& cmd : pi->EnqueuedPackets) {
                SOCK_SendPacket(s, cmd, 0, true);
            }
            pi->EnqueuedPackets.clear();
        }
        break;
    }
}

// Ported from srvmgr/srvmgr.cpp:2539 (recv0).
int RecvServerFramed(SOCKET s, char* buf, int len, int flags) {
    SOCKET hat_socket = g_Director->hat_ll_driver.listen_socket.socket;

    int16_t p_id = -1;
    if (g_Director->ll_driver.connection_sockets != nullptr) {
        for (uint32_t i = 0; i < g_Director->ll_driver.max_connections; i++) {
            A2NetSock* conn = g_Director->ll_driver.connection_sockets + i;
            if (conn->socket == s) {
                if (conn->manager == nullptr) {
                    netlog::logf("EVT", "recv: socket=%llx has NULL network structure",
                                 (unsigned long long)s);
                    Printf("Warning: received packet from player with NULL network structure!\n");
                    memset(buf, 0, static_cast<size_t>(len));
                    return -1;
                }
                p_id = static_cast<int16_t>(conn->manager->player_id);
                break;
            }
        }
    }

    if (p_id == -1 && s != hat_socket) {
        netlog::logf("EVT", "recv: packet from unknown player socket=%llx",
                     (unsigned long long)s);
        Printf("Warning: received packet from unknown player!\n");
        memset(buf, 0, static_cast<size_t>(len));
        return -1;
    }

    (void)flags;
    constexpr int kMaxExtendedPerCall = 64;
    for (int ext_count = 0; ext_count < kMaxExtendedPerCall; ++ext_count) {
        int r = recv(s, buf, 4, 0);
        if (r != 4) {
            return -1;
        }
        if (*reinterpret_cast<int32_t*>(buf) == 0) {
            return 0;
        }

        if (!RecvExactServer(s, reinterpret_cast<uint8_t*>(buf + 4), 4)) {
            return -1;
        }

        int32_t pkt_size = *reinterpret_cast<int32_t*>(buf);
        uint32_t pkt_flags = *reinterpret_cast<uint32_t*>(buf + 4);

        if ((pkt_flags & 0x80100000u) == 0x80100000u) {
            if (pkt_size < 0 || pkt_size > 0x100000) {
                return -1;
            }

            std::vector<uint8_t> rd(static_cast<size_t>(pkt_size));
            if (pkt_size > 0 && !RecvExactServer(s, rd.data(), pkt_size)) {
                return -1;
            }

            Packet pack;
            pack.Reset();
            for (int32_t i = 0; i < pkt_size; i++) {
                pack.WriteUInt8(rd[static_cast<size_t>(i)]);
            }
            pack.Seek(0);

            netlog::hex("CLI->SRV", &rd[0], (size_t)pkt_size, "EXT player=%d id=0x%02X", p_id,
                        pkt_size > 0 ? rd[0] : 0);

            if (!ProcessClientExtendedPacket(p_id, pack)) {
                return -1;
            }

            memset(buf, 0, static_cast<size_t>(len));
            if (!SOCK_WaitEvent(s, 0)) {
                return -2;
            }
            continue;
        }

        if (pkt_size < 0 || pkt_size + 8 > len) {
            return -1;
        }

        if (pkt_size > 0 && !RecvExactServer(s, reinterpret_cast<uint8_t*>(buf + 8), pkt_size)) {
            return -1;
        }
        return pkt_size + 8;
    }
    return -2;
}

namespace {

#ifdef SRV_LOG
struct ClientLogNode {
    SOCKET s;
    std::string ip;
    std::string name;
    ClientLogNode* n;
    ClientLogNode* p;
};

ClientLogNode* g_ClientLogHead = nullptr;
std::mutex g_ClientLogMutex;
#endif

bool IsPeerIpBanned(const char* ip_str) {
    if (ip_str == nullptr || ip_str[0] == '\0') {
        return false;
    }

    for (int i = 0; i < IntSize(g_Director->server_config.banned_ips); i++) {
        if (_stricmp(g_Director->server_config.banned_ips[i].c_str(), ip_str) == 0) {
            return true;
        }
    }

    IPFilter::IPFFile ipf;
    ipf.ReadIPF("ban.ip", true);
    if (!ipf.Entries.empty() && ipf.CheckAddress(ip_str) == -1) {
        return true;
    }

    return false;
}

} // namespace

// Ported from srvmgr/srvmgr.cpp:2426 (accept0 @ 5BB6AE).
SOCKET AcceptServerSocket(SOCKET s, sockaddr* addr, int* addrlen) {
    SOCKET r = accept(s, addr, addrlen);
    if (r == INVALID_SOCKET) {
        return INVALID_SOCKET;
    }

    char ip_buf[32] = {};
    if (addr != nullptr && addr->sa_family == AF_INET) {
        const sockaddr_in* sin = reinterpret_cast<const sockaddr_in*>(addr);
        std::snprintf(ip_buf, sizeof(ip_buf), "%u.%u.%u.%u",
                      sin->sin_addr.S_un.S_un_b.s_b1,
                      sin->sin_addr.S_un.S_un_b.s_b2,
                      sin->sin_addr.S_un.S_un_b.s_b3,
                      sin->sin_addr.S_un.S_un_b.s_b4);
        netlog::conn("ACCEPT", (uint64_t)r, ip_buf, ntohs(sin->sin_port));
        if (IsPeerIpBanned(ip_buf)) {
            netlog::logf("EVT", "banned IP %s rejected", ip_buf);
            Printf("Connection from banned IP %s rejected", ip_buf);
            closesocket(r);
            WSASetLastError(WSAECONNRESET);
            return INVALID_SOCKET;
        }
    }

#ifdef SRV_LOG
    {
        std::lock_guard<std::mutex> lock(g_ClientLogMutex);
        ClientLogNode* c = g_ClientLogHead;
        g_ClientLogHead = new ClientLogNode{r, ip_buf, std::string(), c, nullptr};
        if (c != nullptr) {
            c->p = g_ClientLogHead;
        }
    }
#endif

    return r;
}

// Ported from srvmgr/srvmgr.cpp:2517 (closesocket0 @ 5BB6A8).
int CloseServerSocket(SOCKET s) {
    netlog::conn("CLOSE", (uint64_t)s, nullptr, 0);
#ifdef SRV_LOG
    {
        std::lock_guard<std::mutex> lock(g_ClientLogMutex);
        ClientLogNode* c = g_ClientLogHead;
        while (c != nullptr && c->s != s) {
            c = c->n;
        }
        if (c != nullptr) {
            ClientLogNode* t = c->n;
            if (c->p != nullptr) {
                c->p->n = t;
                if (t != nullptr) {
                    t->p = c->p;
                }
            } else {
                g_ClientLogHead = t;
                if (t != nullptr) {
                    t->p = nullptr;
                }
            }
            delete c;
        }
    }
#endif
    return closesocket(s);
}

} // namespace tangar_hat
