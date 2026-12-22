#ifndef SERVER_HPP_INCLUDED
#define SERVER_HPP_INCLUDED

#include "listener.h"
#include "config.h"
#include "socket.h"
#include "server_id.h"

#define SERVER_CONNECTED 0x00000001
#define SERVER_LOGGED_IN 0x00000002

#define SERVER_CAP_DETAILED_INFO 0x00000001
#define SERVER_CAP_FIXED_MAPLIST 0x00000002
#define SERVER_CAP_SOFTCORE      0x00000004

#define SVF_CLOSED	        0x00000001
#define SVF_PVM		        0x00000002
#define SVF_MUTED	        0x00000004
#define SVF_ADVPVM	        0x00000040
#define SVF_ONEMAP	        0x00000080
#define SVF_NOHEALING       0x00000100
#define SVF_NOOBSRV	        0x00000200
#define SVF_SOFTCORE        0x00000400
#define SVF_NODROP	        0x00000800
#define SVF_FNODROP	        0x00001000
#define SVF_NOSAVING        0x00002000
#define SVF_SANDBOX         0x00004000
#define SVF_ENTERMAGE       0x00008000
#define SVF_ENTERWARRIOR    0x00010000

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
};

extern std::vector<HatServer*> Servers;

bool SV_Login(ServerConnection* conn, Packet& pack);
bool SV_UpdateInfo(ServerConnection* conn, Packet& pack);
bool SV_UpdateInfo20(ServerConnection* conn, Packet& pack);
bool SV_Initialized20(ServerConnection* conn, Packet& pack);
bool SV_ReturnCharacter(ServerConnection* conn, Packet& pack);
bool SV_ConfirmClient(ServerConnection* conn, Packet& pack);
bool SV_RejectClient(ServerConnection* conn, Packet& pack);
uint32_t SV_TryClient(ServerConnection* conn, uint32_t id1, uint32_t id2, std::string login, std::string nickname, uint8_t sex);

bool SVCMD_Welcome(ServerConnection* conn);
bool SVCMD_ReceivedCharacter(ServerConnection* conn, std::string login);

bool SV_AddConnection(SOCKET socket, sockaddr_in addr);
HatServer* SV_FindServerForLogin(const std::string& peer_addr, uint32_t server_id, const std::string& adv_addr);
bool SV_Process(HatServer* srv);
bool SV_Control(ServerConnection* conn, Packet& pack);
bool SV_SendControl(HatServer* srv, Packet& inner);
void SV_Disconnect(HatServer* srv);
void SV_DisconnectPending();

bool SL_Initialized(HatServer* srv, Packet& pack);
bool SL_Shutdown(HatServer* srv, Packet& pack);
bool SL_UpdateInfo(HatServer* srv, Packet& pack);
bool SL_Broadcast(HatServer* srv, Packet& pack);

bool SLCMD_Screenshot(HatServer* srv, std::string login, uint32_t uid, bool done, std::string url);
bool SLCMD_MutePlayer(HatServer* srv, std::string login, uint32_t unmutedate);

void Net_ProcessServers();

#endif // SERVER_HPP_INCLUDED
