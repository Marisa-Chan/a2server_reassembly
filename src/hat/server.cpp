#include "server.h"
#include "campaign_db.h"
#include "core/time_util.h"
#include "login.h"
#include "utils.h"
#include "session.h"
#include "socket.h"
#include "status.h"
#include "core/netlog.h"

std::vector<HatServer*> Servers;
std::vector<ServerConnection*> PendingServerConnections;

namespace {

bool IsServerPeerAllowed(const HatServer* srv, const std::string& peer_addr) {
    if (srv == nullptr) {
        return false;
    }
    if (srv->IAddress.empty() || srv->IAddress == "0.0.0.0") {
        return true;
    }
    return srv->IAddress == peer_addr;
}

} // namespace

HatServer* SV_FindServerForLogin(const std::string& peer_addr, uint32_t server_id, const std::string& adv_addr) {
    if (server_id != 0) {
        for (HatServer* srv : Servers) {
            if (srv && static_cast<uint32_t>(srv->Number) == server_id && IsServerPeerAllowed(srv, peer_addr)) {
                return srv;
            }
        }
    }

    // Fallback: match advertised "host:port" carried in HAT_LOGIN's name field.
    std::vector<std::string> parts = Explode(Trim(adv_addr), ":");
    if (parts.size() == 2 && CheckInt(parts[1])) {
        std::string adv_host = Trim(parts[0]);
        uint16_t adv_port = static_cast<uint16_t>(StrToInt(parts[1]));
        for (HatServer* srv : Servers) {
            if (srv && srv->Port == adv_port && (srv->Address.empty() || srv->Address == adv_host) && IsServerPeerAllowed(srv, peer_addr)) {
                return srv;
            }
        }
    }

    return nullptr;
}

uint32_t SV_TryClient(ServerConnection* conn, uint32_t id1, uint32_t id2, std::string login, std::string nickname, uint8_t sex)
{
    char* data = NULL;
    uint32_t size = 0;

    std::string nickname1 = nickname;
    std::string nickname2;
    CharacterProgress progress;

    if(!Login_GetCharacter(login, id1, id2, size, data, nickname2, false, &progress) || !data)
    {
        Printf(LOG_Error, "[DB] Error: Login_GetCharacter(\"%s\", %u, %u, <size>, <data>, <nickname>).\n", login.c_str(), id1, id2);
        return 0xBADFACE0;
    }

    size_t n1w = nickname1.find_first_of('|');
    if(n1w != nickname1.npos) nickname1.erase(n1w);
    if(nickname1 != nickname2)
    {
        Printf(LOG_Hacking, "[CS] %s - Hacking: tried to change nickname from \"%s\" to \"%s\"!\n", login.c_str(), nickname2.c_str(), nickname1.c_str());
        delete[] data;
        return 0xBADFACE2;
    }

    SESSION_AddLogin(id1, id2);

    constexpr uint32_t kProgressTrailerSize = 16;
    constexpr uint32_t kProgressTrailerMagic = 0x54524541u; // "TREA"

    ByteStream pack;
    pack << (uint8_t)0xDD;
    pack << (uint32_t)(size + nickname.length() + login.length() + 0x18 + kProgressTrailerSize);
    pack << (uint32_t)id1 << (uint32_t)id2;
    pack << (uint32_t)login.length();
    pack << (uint32_t)nickname.length();
    pack << (uint32_t)size;
    pack << (uint32_t)sex;
    pack.AppendData((uint8_t*)data, size);
    pack.AppendData((uint8_t*)login.c_str(), login.length());
    pack.AppendData((uint8_t*)nickname.c_str(), nickname.length());
    pack << kProgressTrailerMagic;
    pack << progress.completed_circles;
    pack << progress.ascended;
    pack << static_cast<uint16_t>(0);
    pack << static_cast<uint32_t>(progress.collected_treasures & 0xFFFFFFFFULL);
    pack << static_cast<uint32_t>(progress.collected_treasures >> 32);

    delete[] data;

    if(SOCK_SendPacket(conn->Socket, pack, conn->Version) != 0)
    {
        SESSION_DelLogin(id1, id2);
        return 0xBADFACE1;
    }

    return 0;
}


bool SV_Login(ServerConnection* conn, ByteStream& pack)
{
    uint8_t cr = 0;
    pack >> cr;
    if (!pack) {
        return false;
    }
    cr ^= 0xD1;
    if (cr == key_20[0]) {
        conn->Version = 20;
    } else if (cr == key_11[0]) {
        conn->Version = 11;
    } else if (cr == key_10[0]) {
        conn->Version = 10;
    } else if (cr == key_08[0]) {
        conn->Version = 7;
    }

    if (conn->Version == 0) {
        Printf(LOG_Error, "[SV] Server (%s:%u) tried to connect with unknown version (sig %02X).\n",
               conn->PeerAddr.c_str(), conn->PeerPort, cr ^ 0xD1);
        return false;
    }

    PACKET_Crypt(pack, conn->Version);

    uint8_t pkt_id = 0;
    uint32_t server_id = 0;
    std::string adv_addr;
    pack >> pkt_id >> server_id >> adv_addr;
    if (!pack || pkt_id != 0xD1) {
        Printf(LOG_Error, "[SV] Invalid login packet (id=%02X) from %s:%u.\n",
               pkt_id, conn->PeerAddr.c_str(), conn->PeerPort);
        return false;
    }

    HatServer* pending_target = nullptr;
    if (conn->Parent == nullptr) {
        pending_target = SV_FindServerForLogin(conn->PeerAddr, server_id, adv_addr);
        if (pending_target == nullptr) {
            Printf(LOG_Error, "[SV] Rejected server login from %s:%u (server_id=%u, addr=\"%s\"): no matching server configured.\n",
                   conn->PeerAddr.c_str(), conn->PeerPort, server_id, adv_addr.c_str());
            return false;
        }
        conn->ID = pending_target->Number;
    }

    if (!SVCMD_Welcome(conn)) {
        return false;
    }

    if (pending_target != nullptr) {
        if (pending_target->Connection != nullptr) {
            SV_Disconnect(pending_target);
        }
        conn->Parent = pending_target;
        conn->Active = true;
        pending_target->Connection = conn;
        pending_target->ShuttingDown = false;
        pending_target->Info.PlayerCount = 0;
    }

    conn->Flags |= SERVER_LOGGED_IN;

    Printf(LOG_Trivial, "[SV] Server ID %u connected (%s:%u).\n",
           conn->ID, conn->PeerAddr.c_str(), conn->PeerPort);

    return true;
}

bool SVCMD_Welcome(ServerConnection* conn)
{
    ByteStream pack;
    pack << (uint8_t)0xD5;
    /*
    if((conn->Parent->Info.ServerCaps & SERVER_CAP_SOFTCORE) != SERVER_CAP_SOFTCORE)
        pack << (uint32_t)Config::HatID;
    else pack << (uint32_t)Config::HatIDSoftcore;*/
    /*
    if (conn->Parent->Info.ServerMode & SVF_SOFTCORE)
        pack << (uint32_t)Config::HatIDSoftcore;
    else if (conn->Parent->Info.ServerMode & SVF_SANDBOX)
        pack << (uint32_t)Config::HatIDSandbox;
    else pack << (uint32_t)Config::HatID;*/
    pack << (uint32_t)Config::HatID;
    pack << (uint32_t)1;

    return (SOCK_SendPacket(conn->Socket, pack, conn->Version) == 0);
}

bool SV_UpdateInfo(ServerConnection* conn, ByteStream& pack)
{
    uint8_t packet_id;

    uint8_t p_size, p_plcount, p_level, p_type;
    pack >> packet_id;

    if(packet_id != 0xD2) return false;
    pack >> p_plcount >> p_level >> p_type >> p_size;

    if(p_plcount == 0xFF &&
       p_level == 0xFF &&
       p_type == 0xFF &&
       p_size == 0xFF)
    {
        conn->Parent->ShuttingDown = true;
        Printf(LOG_Trivial, "[SV] Server ID %u is shutting down.\n", conn->ID);
        return true;
    }

    std::string p_mapname;
    pack >> p_mapname;

    if(p_plcount != conn->Parent->Info.PlayerCount ||
       p_level != conn->Parent->Info.MapLevel ||
       p_type != conn->Parent->Info.GameMode ||
       p_size != conn->Parent->Info.MapWidth ||
       p_mapname != conn->Parent->Info.MapName)
    {
        conn->Parent->Info.ServerCaps &= ~SERVER_CAP_DETAILED_INFO;
        conn->Parent->Info.PlayerCount = p_plcount;
        conn->Parent->Info.MapName = p_mapname;
        conn->Parent->Info.MapWidth = p_size;
        conn->Parent->Info.MapHeight = p_size;
        conn->Parent->Info.MapLevel = p_level;
        conn->Parent->Info.GameMode = p_type;
        conn->Parent->Info.ServerMode = 0;

        if(conn->Parent->Info.GameMode != GAMEMODE_Arena &&
           conn->Parent->Info.GameMode != GAMEMODE_Cooperative &&
           conn->Parent->Info.GameMode != GAMEMODE_Campaign)
            Printf(LOG_Warning, "[SV] Warning: server ID %u is serving with unknown gamemode (%u).\n", conn->ID, conn->Parent->Info.GameMode);
    }

    ST_ScheduleGeneration();

    return true;
}

bool SV_ReturnCharacter(ServerConnection* conn, ByteStream& pack)
{
    uint8_t packet_id;
    pack >> packet_id;

    if(packet_id != 0xCF) return false;

    uint32_t p_size;
    uint32_t p_id1, p_id2, p_loglen, p_chrlen;
    pack >> p_size >> p_id1 >> p_id2 >> p_loglen >> p_chrlen;
    if (!p_chrlen || p_loglen > 1024 || p_chrlen > 0x100000) {
        Printf(LOG_Error, "[SV] Received invalid character lengths (chr=%u, login=%u) from server ID %u!\n", p_chrlen, p_loglen, conn->ID);
        return true;
    }

    char* p_logname_c = new char[p_loglen + 1];
    p_logname_c[p_loglen] = 0;
    char* p_chrdata = new char[p_chrlen];
    pack.GetData((uint8_t*)p_chrdata, p_chrlen);
    pack.GetData((uint8_t*)p_logname_c, p_loglen);
    std::string p_logname(p_logname_c);
    delete[] p_logname_c;

    CCharacter chr;
    ByteStream bs;
    std::vector<uint8_t>& bsb = bs.GetBuffer();
    for(uint32_t i = 0; i < p_chrlen; i++)
        bsb.push_back(p_chrdata[i]);

    delete[] p_chrdata;
    p_chrdata = nullptr;

    if(!chr.LoadFromStream(bs))
    {
        Printf(LOG_Error, "[SV] Received bad character from server ID %u!\n", conn->ID);
        return true;
    }

    if(!Login_Exists(p_logname))
    {
        Printf(LOG_Error, "[SV] Received character \"%s\" for non-existent login \"%s\" from server ID %u!\n", chr.Nick.c_str(), p_logname.c_str(), conn->ID);
        return true;
    }

    bool sent_s = true;

    if(!Login_CharExists(p_logname, chr.Id1, chr.Id2, true))
    {
        if (conn->Parent->Info.GameMode == GAMEMODE_Softcore)
            chr.HatId = Config::HatIDSoftcore;
        else if (conn->Parent->Info.GameMode == GAMEMODE_Sandbox)
            chr.HatId = Config::HatIDSandbox;
        else if (conn->Parent->Info.GameMode == GAMEMODE_Campaign)
            chr.HatId = Config::HatIDCampaign;
        else chr.HatId = Config::HatID;
        if (conn->Parent->HatId >= 0)
            chr.HatId = conn->Parent->HatId;
    }

    bool should_unlock = true;
    bool should_save = true;
    if(should_save && ((chr.Id2 & 0x3F000000) != 0x3F000000))
    {
        uint32_t srvHatId;
        if (conn->Parent->Info.GameMode == GAMEMODE_Softcore)
            srvHatId = Config::HatIDSoftcore;
        else if (conn->Parent->Info.GameMode == GAMEMODE_Sandbox)
            srvHatId = Config::HatIDSandbox;
        else if (conn->Parent->Info.GameMode == GAMEMODE_Campaign)
            srvHatId = Config::HatIDCampaign;
        else srvHatId = Config::HatID;
        if (conn->Parent->HatId >= 0)
            srvHatId = conn->Parent->HatId;

        bool server_nosaving = ((conn->Parent->Info.ServerMode & SVF_NOSAVING) == SVF_NOSAVING);

        if(server_nosaving)
        {
            should_save = false;
            Printf(LOG_Trivial, "[SV] Not saving login \"%s\" (SVG_NOSAVING is set, flags %08X).\n", p_logname.c_str(), conn->Parent->Info.ServerMode);
        }
        else if(conn->Parent->Info.GameMode == GAMEMODE_Arena)
        {
            should_save = false;
            Printf(LOG_Trivial, "[SV] Not saving login \"%s\" (Arena).\n", p_logname.c_str());
        }
        else if(conn->Parent->Info.GameMode == GAMEMODE_Campaign &&
                Campaign_IsCharacterArchivedOrDeleted(p_logname, p_id1, p_id2, conn->Parent->ActiveCampaignId))
        {
            should_save = false;
            Printf(LOG_Trivial, "[SV] Not saving login \"%s\" (Campaign character archived/deleted).\n", p_logname.c_str());
        }
        else if(conn->Parent->Info.GameMode == GAMEMODE_Campaign && conn->Parent->CampaignInMission)
        {
            if (Login_CharExists(p_logname, p_id1, p_id2, true)) {
                should_save = false;
                Printf(LOG_Trivial, "[SV] Not saving login \"%s\" (Campaign in-mission).\n", p_logname.c_str());
            } else {
                // Brand-new character created mid-mission (still retarded=1 in DB):
                // save its initial starter baseline once so it becomes selectable (retarded=0).
                if (chr.HatId != srvHatId) {
                    chr.HatId = srvHatId;
                }
                Printf(LOG_Info, "[SV] Saving initial baseline for new campaign character \"%s\" (login \"%s\").\n",
                       chr.Nick.c_str(), p_logname.c_str());
            }
        }
        else if(chr.HatId != srvHatId)
        {
            //should_save = false;
            //Printf(LOG_Trivial, "[SV] Not saving login \"%s\" (chr.HatId==%d != srvHatId==%d; GameMode=%d)\n", chr.HatId, srvHatId, conn->Parent->Info.GameMode);
            Printf(LOG_Error, "[SV] Server ID %u sent login \"%s\" with bad HatID (chr.HatId==%d != srvHatId==%d; GameMode==%d); saving with srvHatId.\n",
                conn->ID, p_logname.c_str(), chr.HatId, srvHatId, conn->Parent->Info.GameMode);
            chr.HatId = srvHatId;
        }
    }

    ByteStream obs;
    if(!chr.SaveToStream(obs))
    {
        Printf(LOG_Error, "[SV] Internal error: unable to save A2C for character \"%s\", login \"%s\" from server ID %u!\n", chr.Nick.c_str(), p_logname.c_str(), conn->ID);
        return true;
    }

    std::vector<uint8_t>& obsb = obs.GetBuffer();
    p_chrdata = new char[obsb.size()];
    for(uint32_t i = 0; i < obsb.size(); i++)
        p_chrdata[i] = obsb[i];
    p_chrlen = obsb.size();

    bool p__locked_hat, p__locked;
    uint32_t p__id1, p__id2;
    ServerIDType p__srvid;

    if(!Login_GetLocked(p_logname, p__locked_hat, p__locked, p__id1, p__id2, p__srvid))
    {
        Printf(LOG_Error, "[DB] Error: Login_GetLocked(\"%s\", ..., ..., ..., ...).\n", p_logname.c_str());
        delete[] p_chrdata;
        return true;
    }

    if(p__locked_hat)
    {
        Printf(LOG_Error, "[SV] Warning: server tried to return character for hat-locked login \"%s\".\n", p_logname.c_str());
        should_save = false;
        should_unlock = false;
    }
    else if(!p__locked)
    {
        Printf(LOG_Error, "[SV] Warning: server tried to return character for unlocked login \"%s\".\n", p_logname.c_str());
        should_save = false;
        should_unlock = false;
    }
    else if(p__id1 != p_id1 || p__id2 != p_id2)
    {
        Printf(LOG_Error, "[SV] Warning: server tried to return different character (%u:%u as opposed to locked %u:%u).\n", p_id1, p_id2, p__id1, p__id2);
        should_save = false;
        should_unlock = false;
    }
    else if(p__srvid != conn->ID)
    {
        Printf(LOG_Error, "[SV] Warning: server tried to return character while not owning it!\n");
        should_save = false;
        should_unlock = false;
    }

    if(should_save && !Login_SetCharacter(p_logname, p_id1, p_id2, p_chrlen, p_chrdata, chr.Nick, p__srvid))
        Printf(LOG_Error, "[DB] Error: Login_SetCharacter(\"%s\", %u, %u, %u, %p, \"%s\").\n", p_logname.c_str(), p_id1, p_id2, p_chrlen, static_cast<void*>(p_chrdata), chr.Nick.c_str());
    else
    {
        Printf(LOG_Info, "[SV] Received character \"%s\" for login \"%s\" from server ID %u.\n", chr.Nick.c_str(), p_logname.c_str(), conn->ID);
        sent_s = SVCMD_ReceivedCharacter(conn, p_logname);
        should_unlock = true;
    }

    if (should_unlock) {
        Login_SetLocked(p_logname, false, false, 0, 0, UNDEFINED); // character left the server, so unlock it
    }
    if ((conn->Parent->Info.ServerCaps & SERVER_CAP_DETAILED_INFO) != 0) {
        std::string lower_login = ToLower(p_logname);
        for (size_t i = 0; i < conn->Parent->Info.Locked.size(); ++i) {
            if (ToLower(conn->Parent->Info.Locked[i]) == lower_login) {
                conn->Parent->Info.Locked.erase(conn->Parent->Info.Locked.begin() + i);
                --i;
            }
        }
        if (should_unlock) {
            bool removed_player = false;
            for (size_t i = 0; i < conn->Parent->Info.Players.size(); ++i) {
                if (ToLower(conn->Parent->Info.Players[i].Login) == lower_login) {
                    conn->Parent->Info.Players.erase(conn->Parent->Info.Players.begin() + i);
                    removed_player = true;
                    --i;
                }
            }
            if (removed_player) {
                conn->Parent->Info.PlayerCount = static_cast<uint32_t>(conn->Parent->Info.Players.size());
            }
        }
    }


    delete[] p_chrdata;
    return sent_s;
}

bool SVCMD_ReceivedCharacter(ServerConnection* conn, std::string login)
{
    ByteStream pck;
    pck << (uint8_t)0xD3;
    pck << (uint32_t)0;
    pck << login;

    return (SOCK_SendPacket(conn->Socket, pck, conn->Version) == 0);
}

bool SV_ConfirmClient(ServerConnection* conn, ByteStream& pack)
{
    uint8_t packet_id;
    pack >> packet_id;

    if(packet_id != 0xD8) return false;
    uint32_t p_id1 = 0, p_id2 = 0;
    pack >> p_id1 >> p_id2;
    SESSION_SetLogin(p_id1, p_id2, 0);

    return true;
}

bool SV_RejectClient(ServerConnection* conn, ByteStream& pack)
{
    uint8_t packet_id;
    pack >> packet_id;

    if(packet_id != 0xD9) return false;
    uint32_t p_size = 0, p_id1 = 0, p_id2 = 0, p_reason = 0;
    pack >> p_size >> p_id1 >> p_id2 >> p_reason;
    SESSION_SetLogin(p_id1, p_id2, p_reason);

    return true;
}

bool SV_AddConnection(SOCKET socket, sockaddr_in addr)
{
    std::string saddr = inet_ntoa(addr.sin_addr);
    uint16_t sport = ntohs(addr.sin_port);

    // Optional legacy fixed-port match if IntServerAddr matches the peer directly.
    for (HatServer* srv : Servers) {
        if (srv != nullptr && srv->IAddress == saddr && srv->IPort != 0 && srv->IPort == sport) {
            if (srv->Connection != nullptr) {
                SV_Disconnect(srv);
            }
            ServerConnection* conn = new ServerConnection();
            conn->Parent = srv;
            conn->PeerAddr = saddr;
            conn->PeerPort = sport;
            conn->ConnectTime = GetTicksMs();
            conn->Parent->ShuttingDown = false;
            conn->Parent->Info.PlayerCount = 0;
            conn->Active = true;
            conn->Version = 0;
            conn->Socket = socket;
            conn->Flags = SERVER_CONNECTED;
            conn->Receiver.Connect(socket);
            conn->ID = srv->Number;
            srv->Connection = conn;
            return true;
        }
    }

    // Ephemeral-port connection: hold until 0xD1 (HAT_LOGIN) identifies the server.
    ServerConnection* conn = new ServerConnection();
    conn->Parent = nullptr;
    conn->PeerAddr = saddr;
    conn->PeerPort = sport;
    conn->ConnectTime = GetTicksMs();
    conn->Active = false;
    conn->Version = 0;
    conn->Socket = socket;
    conn->Flags = SERVER_CONNECTED;
    conn->Receiver.Connect(socket);
    conn->ID = UNDEFINED;
    PendingServerConnections.push_back(conn);
    return true;
}

bool SV_Process(HatServer* srv)
{
    ServerConnection* conn = srv->Connection;
    if(!conn) return false;
    if(!(conn->Flags & SERVER_CONNECTED)) return false;
    if(!conn->Receiver.Receive(conn->Version)) return false;

    ByteStream pack;
    while(conn->Receiver.GetPacket(pack))
    {
        if(!(conn->Flags & SERVER_LOGGED_IN))
        {
            if(!SV_Login(conn, pack)) return false;
            return true;
        }

        uint8_t packet_id;
        pack >> packet_id;
        pack.ResetPosition();

        {
            uint8_t* nd = NULL; uint32_t nsz = 0;
            pack.GetAllData(nd, nsz);
            if(nd)
            {
                netlog::HatSink().Hex("SRV->HAT", nd, nsz, "layer pkt from server ID %u id=0x%02X",
                            srv->Number, packet_id);
                delete[] nd;
            }
        }

        switch(packet_id)
        {
            default:
                Printf(LOG_Error, "[SV] Received unknown packet %02X (from server ID %u).\n", packet_id, srv->Number);
                return false;
            case 0x64:
                break;
            case 0xD2: // info update
                if(!SV_UpdateInfo(conn, pack)) return false;
                break;
            case 0x03: // initialized notification
                //Printf("[SV] Server ID %u started.\n", conn->ID);
                conn->Active = true;
                srv->ShuttingDown = false;
                break;
            case 0xE0: // ? char update? dunno what's it, needs investigation
                break;
            case 0xCF: // character return
                if(!SV_ReturnCharacter(conn, pack)) return false;
                break;
            case 0xD8: // client accept
                if(!SV_ConfirmClient(conn, pack)) return false;
                break;
            case 0xD9: // client reject
                if(!SV_RejectClient(conn, pack)) return false;
                break;
            case 0xE3: // merged server control packet (PacketData envelope)
                if(!SV_Control(conn, pack)) return false;
                break;
        }
    }

    return true;
}

bool SV_Control(ServerConnection* conn, ByteStream& pack)
{
    uint8_t outer_id = 0;
    uint32_t payload_size = 0;
    pack >> outer_id >> payload_size;
    if (!pack || outer_id != 0xE3 || payload_size == 0 || payload_size > 0x10000 ||
        pack.GetLength() < 5 + payload_size) {
        Printf(LOG_Error, "[SV] Invalid control envelope (id=%02X, size=%u) from server ID %u.\n",
               outer_id, payload_size, conn->ID);
        return false;
    }

    std::vector<uint8_t> buf(payload_size);
    pack.GetData(buf.data(), payload_size);

    ByteStream inner;
    inner.SetAllData(buf.data(), payload_size);

    uint8_t sub_id = 0;
    inner >> sub_id;
    inner.ResetPosition();

    netlog::HatSink().Hex("SRV->HATc", buf.data(), payload_size,
                          "control pkt from server ID %u id=0x%02X",
                          conn->Parent->Number, sub_id);

    switch (sub_id) {
        case 0x10: // initialized notification
            return SL_Initialized(conn->Parent, inner);
        case 0x11: // shutdown notification
            return SL_Shutdown(conn->Parent, inner);
        case 0x12: // map info update, server info update
            return SL_UpdateInfo(conn->Parent, inner);
        case 0x13: // broadcast
            return SL_Broadcast(conn->Parent, inner);
        case 0x20: { // campaign_load_req
            CampaignRecord rec;
            if (Campaign_LoadOrCreateActive(conn->Parent->Number, rec)) {
                conn->Parent->ActiveCampaignId = rec.id;
                conn->Parent->ActiveCampaignCompletedMissions = Campaign_CountCompletedMissions(rec.scenario_blob);
                SLCMD_CampaignState(conn->Parent, rec);
            }
            return true;
        }
        case 0x21: { // campaign_save_req
            uint8_t cmd = 0;
            uint32_t campaign_id = 0, u_status = 0, u_town = 1, blob_len = 0;
            inner >> cmd >> campaign_id >> u_status >> u_town >> blob_len;
            if (!inner || blob_len > 0xE000) {
                return true;
            }
            CampaignRecord rec;
            rec.id = campaign_id;
            rec.server_id = conn->Parent->Number;
            rec.status = static_cast<int32_t>(u_status);
            rec.current_town_id = static_cast<int32_t>(u_town);
            rec.scenario_blob.resize(blob_len);
            if (blob_len > 0) {
                inner.GetData(rec.scenario_blob.data(), blob_len);
            }
            Campaign_SaveState(rec);
            if (conn->Parent->ActiveCampaignId == campaign_id) {
                conn->Parent->ActiveCampaignCompletedMissions = Campaign_CountCompletedMissions(rec.scenario_blob);
            }

            uint32_t char_count = 0;
            inner >> char_count;
            if (inner && char_count <= 32) {
                const uint32_t camp_hat_id = (conn->Parent->HatId >= 0)
                    ? static_cast<uint32_t>(conn->Parent->HatId)
                    : Config::HatIDCampaign;
                for (uint32_t i = 0; i < char_count; i++) {
                    std::string ch_login;
                    uint32_t ch_id1 = 0, ch_id2 = 0, ch_len = 0;
                    inner >> ch_login >> ch_id1 >> ch_id2 >> ch_len;
                    if (!inner || ch_len == 0 || ch_len > 0x10000) {
                        break;
                    }
                    std::vector<uint8_t> ch_buf(ch_len);
                    inner.GetData(ch_buf.data(), ch_len);
                    if (Campaign_IsCharacterArchivedOrDeleted(ch_login, ch_id1, ch_id2, campaign_id)) {
                        continue;
                    }

                    ByteStream ibs;
                    ibs.SetAllData(ch_buf.data(), ch_len);
                    CCharacter chr;
                    if (!chr.LoadFromStream(ibs)) {
                        Printf(LOG_Error, "[campaign] Failed to parse batch-saved character for login \"%s\" (%u,%u).\n",
                               ch_login.c_str(), ch_id1, ch_id2);
                        continue;
                    }
                    chr.HatId = camp_hat_id;

                    ByteStream obs;
                    if (!chr.SaveToStream(obs)) {
                        Printf(LOG_Error, "[campaign] Failed to serialize batch-saved character \"%s\" for login \"%s\".\n",
                               chr.Nick.c_str(), ch_login.c_str());
                        continue;
                    }
                    std::vector<uint8_t>& obsb = obs.GetBuffer();
                    Login_SetCharacter(ch_login, ch_id1, ch_id2, static_cast<uint32_t>(obsb.size()),
                                       reinterpret_cast<char*>(obsb.data()), chr.Nick, conn->Parent->Number);
                }
            }
            return true;
        }
        case 0x22: { // campaign_set_mission
            uint8_t cmd = 0, in_mission = 0;
            inner >> cmd >> in_mission;
            conn->Parent->CampaignInMission = (in_mission != 0);
            Printf(LOG_Info, "[campaign] Server ID %u in_mission=%u\n", conn->Parent->Number, in_mission);
            return true;
        }
        case 0x23: { // campaign_reset_req
            uint8_t cmd = 0, archive_status = 2;
            inner >> cmd >> archive_status;
            CampaignRecord rec;
            if (Campaign_ResetActive(conn->Parent->Number, archive_status, rec)) {
                conn->Parent->ActiveCampaignId = rec.id;
                conn->Parent->ActiveCampaignCompletedMissions = Campaign_CountCompletedMissions(rec.scenario_blob);
                conn->Parent->CampaignInMission = false;
                SLCMD_CampaignState(conn->Parent, rec);
            }
            return true;
        }
        case 0x24: { // campaign_claim_owner
            uint8_t cmd = 0;
            uint32_t campaign_id = 0;
            std::string owner_login;
            inner >> cmd >> campaign_id >> owner_login;
            if (inner && campaign_id != 0 && !owner_login.empty()) {
                Campaign_ClaimOwnerIfEmpty(campaign_id, owner_login);
            }
            return true;
        }
        default:
            return true;
    }
}

bool SV_SendControl(HatServer* srv, ByteStream& inner)
{
    if (srv == nullptr || srv->Connection == nullptr ||
        (srv->Connection->Flags & SERVER_CONNECTED) == 0) {
        return false;
    }

    uint8_t* data = nullptr;
    uint32_t size = 0;
    inner.GetAllData(data, size);
    if (data == nullptr || size == 0 || size > 0x10000) {
        delete[] data;
        return false;
    }

    ByteStream outer;
    outer << static_cast<uint8_t>(0xE3);
    outer << size;
    outer.AppendData(data, size);
    delete[] data;

    return SOCK_SendPacket(srv->Connection->Socket, outer, srv->Connection->Version) == 0;
}

void SV_Disconnect(HatServer* srv)
{
    if(srv->Connection)
    {
        if(srv->ShuttingDown)
            Printf(LOG_Trivial, "[SV] Server ID %u disconnected.\n", srv->Number);
        else Printf(LOG_Error, "[SV] Server ID %u unexpectedly closed connection.\n", srv->Number);
        SOCK_Destroy(srv->Connection->Socket);
        delete srv->Connection;
        srv->Connection = NULL;
    }
}

void SV_DisconnectPending()
{
    for (ServerConnection* conn : PendingServerConnections) {
        if (conn != nullptr) {
            SOCK_Destroy(conn->Socket);
            delete conn;
        }
    }
    PendingServerConnections.clear();
}

void Net_ProcessServers()
{
    uint32_t now = GetTicksMs();
    for (auto it = PendingServerConnections.begin(); it != PendingServerConnections.end();) {
        ServerConnection* conn = *it;
        if (conn == nullptr) {
            it = PendingServerConnections.erase(it);
            continue;
        }
        if (now - conn->ConnectTime > 10000 || !conn->Receiver.Receive(0)) {
            Printf(LOG_Warning, "[SV] Pending server connection from %s:%u closed before login.\n",
                   conn->PeerAddr.c_str(), conn->PeerPort);
            SOCK_Destroy(conn->Socket);
            delete conn;
            it = PendingServerConnections.erase(it);
            continue;
        }
        ByteStream pack;
        if (conn->Receiver.GetPacket(pack)) {
            it = PendingServerConnections.erase(it);
            if (!SV_Login(conn, pack)) {
                SOCK_Destroy(conn->Socket);
                delete conn;
            }
            continue;
        }
        ++it;
    }

    for (HatServer* srv : Servers) {
        if (srv != nullptr && srv->Connection != nullptr) {
            if ((srv->Connection->Flags & SERVER_CONNECTED) == 0 || !SV_Process(srv)) {
                SV_Disconnect(srv);
            }
        }
    }
}

bool SL_Initialized(HatServer* srv, ByteStream& pack)
{
    uint8_t packet_id;
    pack >> packet_id;

    if(packet_id != 0x10) return false;
    uint32_t caps;
    pack >> caps;
    srv->Info.ServerCaps = caps;

    return true;
}

bool SL_Shutdown(HatServer* srv, ByteStream& pack)
{
    uint8_t packet_id;
    pack >> packet_id;
    if(packet_id != 0x11) return false;
    srv->ShuttingDown = true;

    return true;
}

bool SL_UpdateInfo(HatServer* srv, ByteStream& pack)
{
    uint8_t packet_id;
    pack >> packet_id;

    if(packet_id != 0x12) return false;
    uint32_t p_gamemode;
    std::string p_mapname;
    uint8_t p_maplevel;
    uint32_t p_mapwidth;
    uint32_t p_mapheight;
    uint32_t p_maptime;
    uint32_t p_servermode;

    pack >> p_gamemode >> p_mapname >> p_maplevel >> p_mapwidth >> p_mapheight >> p_maptime >> p_servermode;

    if((p_gamemode > 3 && p_gamemode != GAMEMODE_Campaign) || p_maplevel > 4)
    {
        srv->ShuttingDown = true;
        return true;
    }

    uint32_t p_playercount;
    pack >> p_playercount;

    srv->Info.ServerCaps |= SERVER_CAP_DETAILED_INFO;
    srv->Info.PlayerCount = p_playercount;
    srv->Info.MapName = p_mapname;
    srv->Info.MapWidth = p_mapwidth;
    srv->Info.MapHeight = p_mapheight;
    srv->Info.MapLevel = p_maplevel;
    srv->Info.Time = p_maptime;
    srv->Info.GameMode = p_gamemode;

    // magic here
    if (p_gamemode != GAMEMODE_Arena && p_gamemode != GAMEMODE_Campaign)
    {
        if (p_servermode & SVF_CAMPAIGN)
            srv->Info.GameMode = GAMEMODE_Campaign;
        else if (p_servermode & SVF_SOFTCORE)
            srv->Info.GameMode = GAMEMODE_Softcore;
        else if (p_servermode & SVF_SANDBOX)
            srv->Info.GameMode = GAMEMODE_Sandbox;
    }
    // magic ends here

    srv->Info.ServerMode = p_servermode;

    std::vector<ServerPlayer> players_old = srv->Info.Players;
    srv->Info.Players.clear();

    for(size_t i = 0; i < p_playercount; i++)
    {
        uint32_t pp_id1;
        uint32_t pp_id2;
        std::string pp_nickname;
        std::string pp_login;
        bool pp_connected;
        std::string pp_ip;
        pack >> pp_nickname >> pp_login >> pp_id1 >> pp_id2;
        pack >> pp_connected;
        pack >> pp_ip;
        ServerPlayer player;
        player.Id1 = pp_id1;
        player.Id2 = pp_id2;
        player.Nickname = pp_nickname;
        player.Login = pp_login;
        pp_ip = Trim(pp_ip);
        if(pp_ip.length())
        {
            player.IPAddress = pp_ip;
            player.Connected = true;
        }
        else
        {
            player.IPAddress = "";
            for(std::vector<ServerPlayer>::iterator it = players_old.begin(); it != players_old.end(); ++it)
            {
                ServerPlayer& plr = (*it);
                if(plr.Id1 == player.Id1 && plr.Id2 == player.Id2)
                    player.IPAddress = plr.IPAddress;
            }
            player.Connected = false;
        }
        srv->Info.Players.push_back(player);
    }

    uint32_t p_logincount;
    pack >> p_logincount;

    srv->Info.Locked.clear();
    for(size_t i = 0; i < p_logincount; i++)
    {
        std::string p_login;
        pack >> p_login;
        srv->Info.Locked.push_back(p_login);
    }
/*
    if(srv->Number == 22)
    {
        Printf(LOG_Info, "[SV] Server ID %u logins count: %d\n", srv->Number, p_logincount);
        for(size_t i = 0; i < srv->Info.Locked.size(); i++)
            Printf(LOG_Info, "[SV] Server ID %u login: %s\n", srv->Number, srv->Info.Locked[i].c_str());
    }
*/
    ST_ScheduleGeneration();

    return true;
}

bool SL_Broadcast(HatServer* srv, ByteStream& pack)
{
    uint8_t packet_id;
    pack >> packet_id;

    if(packet_id != 0x13) return false;
    std::string message;
    pack >> message;

    Printf(LOG_Info, "[SL] %s\n", message.c_str());

    ByteStream msgP;
    msgP << (uint8_t)0x63;
    msgP << message;

    for (HatServer* target_srv : Servers) {
        if (target_srv != nullptr && target_srv->Connection != nullptr &&
            (target_srv->Connection->Flags & SERVER_CONNECTED) != 0) {
            if (!SV_SendControl(target_srv, msgP)) {
                target_srv->Connection->Flags &= ~SERVER_CONNECTED;
            }
        }
    }

    return true;
}

bool SLCMD_Screenshot(HatServer* srv, std::string login, uint32_t uid, bool done, std::string url)
{
    ByteStream msgP;
    msgP << static_cast<uint8_t>(0x64);
    msgP << login;
    msgP << uid;
    msgP << done;
    msgP << url;
    return SV_SendControl(srv, msgP);
}

bool SLCMD_MutePlayer(HatServer* srv, std::string login, uint32_t unmutedate)
{
    ByteStream msgP;
    msgP << static_cast<uint8_t>(0x65);
    msgP << login;
    msgP << unmutedate;
    return SV_SendControl(srv, msgP);
}

bool SLCMD_CampaignState(HatServer* srv, const CampaignRecord& rec)
{
    ByteStream msgP;
    msgP << static_cast<uint8_t>(0x70);
    msgP << rec.id;
    msgP << static_cast<uint32_t>(rec.current_town_id);
    msgP << static_cast<uint32_t>(rec.scenario_blob.size());
    if (!rec.scenario_blob.empty()) {
        msgP.AppendData(rec.scenario_blob.data(), static_cast<uint32_t>(rec.scenario_blob.size()));
    }
    msgP << rec.owner_login;
    msgP << static_cast<uint64_t>(rec.last_activity_at > 0 ? rec.last_activity_at : 0);
    return SV_SendControl(srv, msgP);
}
