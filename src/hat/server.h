#ifndef SERVER_HPP_INCLUDED
#define SERVER_HPP_INCLUDED

#include "listener.h"
#include "config.h"
#include "socket.h"
#include "core/server_flags.h"
#include "core/server_id.h"

#define SERVER_CONNECTED 0x00000001
#define SERVER_LOGGED_IN 0x00000002

struct ServerPlayer
{
    std::string Nickname;
    std::string Login;
    uint32_t Id1;
    uint32_t Id2;
    bool Connected;
    std::string IPAddress;
};

struct ServerInfo
{
    uint32_t ServerCaps;

    uint32_t Time;
    std::string MapName;
    uint32_t MapWidth;
    uint32_t MapHeight;
    uint32_t MapLevel;
    uint32_t PlayerCount;
    std::string Address;
    uint32_t GameMode;
    uint32_t ServerMode;

    std::vector<ServerPlayer> Players;
    std::vector<std::string> Locked;
};

struct HatServer;

struct ServerConnection
{
    SOCKET Socket;
    uint32_t Flags;
    uint32_t Version;
    ServerIDType ID;
    std::string PeerAddr;
    uint16_t PeerPort;
    uint32_t ConnectTime;

    bool Active;

    PacketReceiver Receiver;

    HatServer* Parent;
};

struct HatServer
{
    ServerIDType Number;
    std::string Name;
    std::string Address;
    unsigned short Port;
    std::string IAddress;
    unsigned short IPort;
    signed int HatId;
    std::string ConfigPath;

    ServerConnection* Connection;

    ServerInfo Info;
    bool ShuttingDown;
    uint32_t ActiveCampaignId = 0;
    uint32_t ActiveCampaignCompletedMissions = 0;
    bool CampaignInMission = false;
};

extern std::vector<HatServer*> Servers;

bool SV_Login(ServerConnection* conn, ByteStream& pack);
bool SV_UpdateInfo(ServerConnection* conn, ByteStream& pack);
bool SV_UpdateInfo20(ServerConnection* conn, ByteStream& pack);
bool SV_Initialized20(ServerConnection* conn, ByteStream& pack);
bool SV_ReturnCharacter(ServerConnection* conn, ByteStream& pack);
bool SV_ConfirmClient(ServerConnection* conn, ByteStream& pack);
bool SV_RejectClient(ServerConnection* conn, ByteStream& pack);
uint32_t SV_TryClient(ServerConnection* conn, uint32_t id1, uint32_t id2, std::string login, std::string nickname, uint8_t sex);

bool SVCMD_Welcome(ServerConnection* conn);
bool SVCMD_ReceivedCharacter(ServerConnection* conn, std::string login);

bool SV_AddConnection(SOCKET socket, sockaddr_in addr);
HatServer* SV_FindServerForLogin(const std::string& peer_addr, uint32_t server_id, const std::string& adv_addr);
bool SV_Process(HatServer* srv);
bool SV_Control(ServerConnection* conn, ByteStream& pack);
bool SV_SendControl(HatServer* srv, ByteStream& inner);
void SV_Disconnect(HatServer* srv);
void SV_DisconnectPending();

bool SL_Initialized(HatServer* srv, ByteStream& pack);
bool SL_Shutdown(HatServer* srv, ByteStream& pack);
bool SL_UpdateInfo(HatServer* srv, ByteStream& pack);
bool SL_Broadcast(HatServer* srv, ByteStream& pack);

bool SLCMD_Screenshot(HatServer* srv, std::string login, uint32_t uid, bool done, std::string url);
bool SLCMD_MutePlayer(HatServer* srv, std::string login, uint32_t unmutedate);
struct CampaignRecord;
bool SLCMD_CampaignState(HatServer* srv, const CampaignRecord& rec);

void Net_ProcessServers();

#endif // SERVER_HPP_INCLUDED
