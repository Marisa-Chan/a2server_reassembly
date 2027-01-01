// Ported from srvmgr/protolayer_hat.cpp. Map/player field mapping:
// map width/height = MapStuff_Instance->map_width/map_height (+0x50000/+0x50004),
// map time = g_Server->map_elapsed_time2 (+0x254)/1000, player id1 = hat_char_id1,
// id2 = flags, login = Player::login, IP = NetClientPeer::buf (the join-time address).

#include "hat_net.h"
#include "../core/dir_finder.h"

#include <cstring>
#include <ctime>
#include <mutex>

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

namespace {

bool SendControlPacket(const ByteStream& inner) {
    HatControlState& hc = g_Director->hat_ctrl;
    if (!hc.Connected || g_Director->hat_connector.active_connects.empty()) {
        return false;
    }
    const std::vector<uint8_t>& buf = inner.GetBuffer();
    if (buf.empty() || buf.size() > sizeof(PacketData::data)) {
        return false;
    }
    PacketData& pkt = g_Director->packets.packet_data;
    pkt.to_player_id = 0;
    pkt.id = HAT_CONTROL;
    pkt.count = static_cast<uint32_t>(buf.size());
    std::memcpy(pkt.data, buf.data(), buf.size());
    g_Director->hat_connector.QueuePacketSend(&pkt);
    return true;
}

} // namespace

// ------------------------------------------------------------- outbound cmds

bool NetCmdHatAuth() {
    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::auth);
    pack.WriteUInt32(g_Director->config.ServerCaps);

    return SendControlPacket(pack);
}

bool NetCmdShutdown() {
    HatControlState& hc = g_Director->hat_ctrl;
    hc.ShuttingDown = true;

    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::shutdown);

    return SendControlPacket(pack);
}

bool NetCmdUpdateInfo() {
    HatControlState& hc = g_Director->hat_ctrl;
    if ((g_Director->config.ServerCaps & SVC_DETAILED_INFO) == 0) {
        return true;
    }

    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::update_info);
    // base information
    if (hc.Info.PlayerCount == 0xFF && hc.Info.MapLevel == 0xFF &&
        hc.Info.GameMode == 0xFF && hc.Info.MapSize == 0xFF) { // shutdown
        return NetCmdShutdown();
    }

    pack.WriteUInt32(hc.Info.GameMode);
    pack.WriteString(hc.Info.MapName);
    pack.WriteUInt8(static_cast<uint8_t>(hc.Info.MapLevel));

    uint32_t p_mapwidth = g_Director->map != nullptr ? static_cast<uint32_t>(g_Director->map->map_width) : 0;
    uint32_t p_mapheight = g_Director->map != nullptr ? static_cast<uint32_t>(g_Director->map->map_height) : 0;
    uint32_t p_maptime = g_Director->server != nullptr ? static_cast<uint32_t>(g_Director->server->map_elapsed_time2 / 1000) : 0;
    pack.WriteUInt32(p_mapwidth - 16);  // Map Width
    pack.WriteUInt32(p_mapheight - 16); // Map Height
    pack.WriteUInt32(p_maptime);        // Map Time
    uint32_t server_flags = g_Director->config.ServerFlags;
    if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN) {
        // Campaign save gating is controlled synchronously via HAT CampaignInMission
        // (NetCmdCampaignSetInMission), not SVF_NOSAVING, so victory commits and
        // mid-mission new-character baselines are saved cleanly.
        server_flags |= SVF_CAMPAIGN;
    }
    pack.WriteUInt32(server_flags);

    // non-AI player roster
    std::vector<Player*> tmp_players;
    if (g_Director->players != nullptr) {
        for (auto it = g_Director->players->list.begin(); it != g_Director->players->list.end();) {
            Player* player = *it++;
            if (player != nullptr && player->is_ai == 0) {
                tmp_players.push_back(player);
            }
        }
    }

    pack.WriteUInt32(static_cast<uint32_t>(tmp_players.size()));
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
            pack.WriteString(reinterpret_cast<const char*>(vd->buf));
        }
    }

    // send the logins to return
    std::string inflight_login;
    if (g_Director->server != nullptr &&
        g_Director->server->hat_upload_tick != 0 &&
        !g_Director->server->FileList.empty()) {
        // 0xCF for FileList[0] was already queued ahead of this control update
        // on the same TCP stream; exclude it so SL_UpdateInfo does not re-add
        // a login that SV_ReturnCharacter just unlocked.
        inflight_login = ToLower(g_Director->server->FileList[0]);
    }

    std::vector<std::string> logins;
    std::string mask = g_Director->config.ChrBase;
    mask += "*";
    for (const DirEntry& entry : FindMatchingFiles(mask)) {
        if (entry.filename.find('.') != std::string::npos) {
            continue;
        }
        if (!inflight_login.empty() && ToLower(entry.filename) == inflight_login) {
            continue;
        }
        logins.push_back(entry.filename);
    }

    pack.WriteUInt32(static_cast<uint32_t>(logins.size()));
    for (const std::string& login : logins) {
        pack.WriteString(login);
    }

    return SendControlPacket(pack);
}

bool NetCmdBroadcast(const std::string& what) {
    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::broadcast);
    pack.WriteString(what);

    return SendControlPacket(pack);
}

bool NetCmdUnlockLogin(const std::string& login) {
    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::unlock_login);
    pack.WriteString(login);

    return SendControlPacket(pack);
}

bool NetCmdCampaignLoad() {
    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::campaign_load_req);
    return SendControlPacket(pack);
}

bool NetCmdCampaignSetInMission(bool in_mission) {
    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::campaign_set_mission);
    pack.WriteUInt8(in_mission ? 1 : 0);
    return SendControlPacket(pack);
}

bool NetCmdCampaignReset(int32_t archive_status) {
    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::campaign_reset_req);
    pack.WriteUInt8(static_cast<uint8_t>(archive_status));
    return SendControlPacket(pack);
}

bool NetCmdCampaignClaimOwner(uint32_t campaign_id, const std::string& owner_login) {
    if (campaign_id == 0 || owner_login.empty()) {
        return false;
    }
    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::campaign_claim_owner);
    pack.WriteUInt32(campaign_id);
    pack.WriteString(owner_login);
    return SendControlPacket(pack);
}

bool NetCmdCampaignSave(int32_t status, bool include_live_snapshots) {
    CampaignRuntime& rt = g_Director->campaign;
    if (rt.campaign_id == 0) {
        return false;
    }
    rt.last_activity_at = static_cast<int64_t>(std::time(nullptr));

    std::vector<uint8_t> blob;
    ScenarioSaveToBuffer(blob);

    ByteStream pack;
    pack.WriteUInt8(hat_ctrl_cmd::campaign_save_req);
    pack.WriteUInt32(rt.campaign_id);
    pack.WriteUInt32(static_cast<uint32_t>(status));
    pack.WriteUInt32(static_cast<uint32_t>(rt.current_town_id));
    pack.WriteUInt32(static_cast<uint32_t>(blob.size()));
    if (!blob.empty()) {
        pack.WriteBytes(blob.data(), blob.size());
    }

    if (include_live_snapshots && !rt.mission_live_snapshots.empty()) {
        uint32_t count = 0;
        for (const auto& kv : rt.mission_live_snapshots) {
            if (!kv.second.char_data.empty() && !kv.second.login.empty()) {
                count++;
            }
        }
        pack.WriteUInt32(count);
        for (const auto& kv : rt.mission_live_snapshots) {
            const MissionPlayerSnapshot& snap = kv.second;
            if (snap.char_data.empty() || snap.login.empty()) {
                continue;
            }
            pack.WriteString(snap.login);
            pack.WriteUInt32(snap.id);
            pack.WriteUInt32(snap.flags);
            pack.WriteUInt32(static_cast<uint32_t>(snap.char_data.size()));
            pack.WriteBytes(snap.char_data.data(), snap.char_data.size());
        }
    } else {
        pack.WriteUInt32(0);
    }

    return SendControlPacket(pack);
}

// --------------------------------------------------------- connection control

void NetHatPrepare() {
    HatControlState& hc = g_Director->hat_ctrl;
    hc.Connected = false;
    hc.ShuttingDown = false;
    hc.LastUpdate = 0;
}

void NetHatOnConnected() {
    HatControlState& hc = g_Director->hat_ctrl;
    hc.Connected = true;
    hc.ShuttingDown = false;
    hc.LastUpdate = GetTicksMs();
    netlog::logf("EVT", "hat control channel active on main HAT connection");
    NetCmdHatAuth();
    if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN) {
        NetCmdCampaignLoad();
        NetCmdCampaignSetInMission(g_Director->campaign.in_mission);
    }
}

void NetHatOnDisconnected() {
    HatControlState& hc = g_Director->hat_ctrl;
    hc.Connected = false;
}

void NetHatHandleControlPacket(const uint8_t* data, uint32_t size) {
    if (data == nullptr || size == 0) {
        return;
    }

    ByteStream pack;
    pack.WriteBytes(data, size);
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
            struct tm parsedTime{};
#ifdef _WIN32
            localtime_s(&parsedTime, &unmutedate);
#else
            localtime_r(&unmutedate, &parsedTime);
#endif
            Player* player = nullptr;
            if (g_Director->players != nullptr) {
                for (Player* p : g_Director->players->list) {
                    if (p != nullptr && p->is_ai == 0 && p->login.compare(login.c_str()) == 0) {
                        player = p;
                        break;
                    }
                }
            }
            PlayerInfo* pi = player != nullptr ? PI_Get(player) : nullptr;
            if (pi != nullptr) {
                pi->UnmuteDate = static_cast<uint32_t>(unmutedate);
                Printf("Player %s (login %s) should be muted until %02d.%02d.%04d %02d:%02d:%02d.",
                       player->name.c_str(), login.c_str(), parsedTime.tm_mday, parsedTime.tm_mon + 1,
                       parsedTime.tm_year + 1900, parsedTime.tm_hour, parsedTime.tm_min, parsedTime.tm_sec);
            }
            break;
        }
        case hat_ctrl_cmd::recv_campaign_state: {
            CampaignRuntime& rt = g_Director->campaign;
            uint32_t cid = pack.ReadUInt32();
            int32_t saved_town_id = static_cast<int32_t>(pack.ReadUInt32());
            if (saved_town_id < 1 || saved_town_id > 3) {
                saved_town_id = 1;
            }
            uint32_t blob_len = pack.ReadUInt32();
            std::vector<uint8_t> blob;
            if (blob_len > 0 && blob_len <= 0xE000) {
                blob.resize(blob_len);
                pack.GetData(blob.data(), blob_len);
            }
            std::string owner_login;
            uint64_t last_activity_u64 = 0;
            if (pack.GetPosition() < pack.GetLength()) {
                owner_login = pack.ReadString();
            }
            if (pack.GetPosition() + 8 <= pack.GetLength()) {
                pack >> last_activity_u64;
            }

            bool is_reset = rt.reset_in_progress ||
                (rt.loaded_from_hat && cid != 0 && rt.campaign_id != 0 && cid != rt.campaign_id);
            if (rt.loaded_from_hat && !is_reset) {
                // Already loaded in this server process (e.g. reconnected to HAT after rotating
                // between city and mission). Keep authoritative in-memory ScenarioState; only
                // backfill missing metadata.
                if (rt.campaign_id == 0) {
                    rt.campaign_id = cid;
                }
                if (rt.owner_login.empty() && !owner_login.empty()) {
                    rt.owner_login = owner_login;
                }
                if (rt.last_activity_at == 0 && last_activity_u64 > 0) {
                    rt.last_activity_at = static_cast<int64_t>(last_activity_u64);
                }
                Printf("[campaign] HAT reconnected for campaign #%u (keeping live state: in_mission=%d, town=%d).",
                       rt.campaign_id, rt.in_mission ? 1 : 0, rt.current_town_id);
                break;
            }

            if (is_reset) {
                rt.ResetForNewCampaign(cid, saved_town_id);
            } else {
                rt.campaign_id = cid;
                rt.current_town_id = saved_town_id;
            }
            rt.owner_login = owner_login;
            rt.last_activity_at = static_cast<int64_t>(last_activity_u64);
            if (!blob.empty() && ScenarioLoadFromBuffer(blob.data(), blob.size())) {
                Printf("[campaign] Loaded campaign #%u from HAT (chapter=%d, town=%d).",
                       rt.campaign_id, rt.state.scenarioChapter, rt.current_town_id);
            } else {
                ScenarioNewGame();
                Printf("[campaign] Initialized fresh campaign #%u (chapter=%d, town=%d).",
                       rt.campaign_id, rt.state.scenarioChapter, rt.current_town_id);
            }
            rt.active = true;
            rt.loaded_from_hat = true;
            rt.reset_in_progress = false;
            rt.scenario_dirty = true;
            if (g_Director->server != nullptr && rt.is_city && g_Director->server->game_started == 0) {
                g_Director->server->RefreshCampaignCityShops();
                g_Director->net_main.SendScenarioState(nullptr);
            }
            break;
        }
        default:
            break;
    }
}

void NetHatShutdown() {
    HatControlState& hc = g_Director->hat_ctrl;
    hc.ShuttingDown = true;
    hc.Connected = false;
}

void NetRegularProc() {
    HatControlState& hc = g_Director->hat_ctrl;
    if (hc.Connected && !hc.ShuttingDown && hc.HaveInfo && GetTicksMs() - hc.LastUpdate > 15000) {
        NetCmdUpdateInfo();
        hc.LastUpdate = GetTicksMs();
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

    if (hc.Connected) {
        NetCmdUpdateInfo();
        hc.LastUpdate = GetTicksMs();
    }
}

namespace {

// Ported from srvmgr/srvmgr_new.cpp:209 (Sv_ProcessClientPacket).
bool ProcessClientExtendedPacket(int16_t player_id, ByteStream& pack) {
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
            for (ByteStream& cmd : pi->EnqueuedPackets) {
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

        if (!hat_wire::RecvExact(s, reinterpret_cast<uint8_t*>(buf + 4), 4)) {
            return -1;
        }

        int32_t pkt_size = *reinterpret_cast<int32_t*>(buf);
        uint32_t pkt_flags = *reinterpret_cast<uint32_t*>(buf + 4);

        if ((pkt_flags & 0x80100000u) == 0x80100000u) {
            if (pkt_size < 0 || pkt_size > 0x100000) {
                return -1;
            }

            std::vector<uint8_t> rd(static_cast<size_t>(pkt_size));
            if (pkt_size > 0 && !hat_wire::RecvExact(s, rd.data(), pkt_size)) {
                return -1;
            }

            ByteStream pack;
            pack.Reset();
            for (int32_t i = 0; i < pkt_size; i++) {
                pack.WriteUInt8(rd[static_cast<size_t>(i)]);
            }
            pack.Seek(0);

            netlog::hex("CLI->SRV", rd.empty() ? nullptr : rd.data(), (size_t)pkt_size, "EXT player=%d id=0x%02X", p_id,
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

        if (pkt_size > 0 && !hat_wire::RecvExact(s, reinterpret_cast<uint8_t*>(buf + 8), pkt_size)) {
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
SOCKET AcceptServerSocket(SOCKET s, sockaddr* addr, socklen_t* addrlen) {
    SOCKET r = accept(s, addr, addrlen);
    if (r == INVALID_SOCKET) {
        return INVALID_SOCKET;
    }

    char ip_buf[INET_ADDRSTRLEN] = {};
    if (addr != nullptr && addr->sa_family == AF_INET) {
        const sockaddr_in* sin = reinterpret_cast<const sockaddr_in*>(addr);
        ::inet_ntop(AF_INET, &sin->sin_addr, ip_buf, sizeof(ip_buf));
        netlog::conn("ACCEPT", (uint64_t)r, ip_buf, ntohs(sin->sin_port));
        if (IsPeerIpBanned(ip_buf)) {
            netlog::logf("EVT", "banned IP %s rejected", ip_buf);
            Printf("Connection from banned IP %s rejected", ip_buf);
            A2CloseSocket(r);
#ifdef _WIN32
            WSASetLastError(WSAECONNRESET);
#else
            errno = ECONNRESET;
#endif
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
    return A2CloseSocket(s);
}

} // namespace tangar_hat
