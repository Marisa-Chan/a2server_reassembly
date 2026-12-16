#include "config.h"
#include "listener.h"
#include "socket.h"
#include "utils.h"

#include "client.h"
#include "login_rate_limiter.h"
#include "server.h"
#include "session.h"
#include "version.h"

#include <winsock2.h>

SOCKET sv_listener = 0, cl_listener = 0;
static bool g_winsock_initialized = false;

bool Net_InitEx(bool init_winsock, std::string* error_out)
{
    if (init_winsock) {
        WSADATA wsd;
        if (WSAStartup(0x0101, &wsd) == 0) {
            g_winsock_initialized = true;
        }
    }

    sv_listener = SOCK_Listen(Config::IHatAddress, Config::IHatPort);
    if (sv_listener == SERR_NOTCREATED) {
        std::string msg = Format("Failed to open HAT server listening socket on %s:%u.",
                                 Config::IHatAddress.c_str(), Config::IHatPort);
        Printf(LOG_FatalError, "[SC] Net_Listen: %s\n", msg.c_str());
        if (error_out != nullptr) {
            *error_out = msg;
        }
        sv_listener = 0;
        if (g_winsock_initialized) {
            WSACleanup();
            g_winsock_initialized = false;
        }
        return false;
    }

    cl_listener = SOCK_Listen(Config::HatAddress, Config::HatPort);
    if (cl_listener == SERR_NOTCREATED) {
        std::string msg = Format("Failed to open HAT client listening socket on %s:%u.",
                                 Config::HatAddress.c_str(), Config::HatPort);
        Printf(LOG_FatalError, "[SC] Net_Listen: %s\n", msg.c_str());
        if (error_out != nullptr) {
            *error_out = msg;
        }
        SOCK_Destroy(sv_listener);
        sv_listener = 0;
        cl_listener = 0;
        if (g_winsock_initialized) {
            WSACleanup();
            g_winsock_initialized = false;
        }
        return false;
    }

    return true;
}

void Net_Init()
{
    if (!Net_InitEx(true, nullptr)) {
        exit(1);
    }
}

void Net_Quit()
{
    if (cl_listener != 0) {
        SOCK_Destroy(cl_listener);
        cl_listener = 0;
    }
    if (sv_listener != 0) {
        SOCK_Destroy(sv_listener);
        sv_listener = 0;
    }
    for (Client* cl : Clients) {
        if (cl != nullptr) {
            if (cl->Socket != 0) {
                SOCK_Destroy(cl->Socket);
                cl->Socket = 0;
            }
            delete cl;
        }
    }
    Clients.clear();

    SV_DisconnectPending();

    for (HatServer* srv : Servers) {
        if (srv != nullptr) {
            SV_Disconnect(srv);
            delete srv;
        }
    }
    Servers.clear();
    SESSION_Clear();
    V_ClearSessions();
    GetGlobalLoginRateLimiter().Clear();
    if (g_winsock_initialized) {
        WSACleanup();
        g_winsock_initialized = false;
    }
}

void Net_Listen()
{
    // check server
    if(SOCK_WaitEvent(sv_listener, 0))
    {
        sockaddr_in sv_addr;
        SOCKET sv_sock = SOCK_Accept(sv_listener, sv_addr);

        if(!SV_AddConnection(sv_sock, sv_addr))
            SOCK_Destroy(sv_sock);
    }

    // check client
    if(SOCK_WaitEvent(cl_listener, 0))
    {
        sockaddr_in cl_addr;
        SOCKET cl_sock = SOCK_Accept(cl_listener, cl_addr);

        if(!CL_AddConnection(cl_sock, cl_addr))
            SOCK_Destroy(cl_sock);
    }

    // process client
    Net_ProcessClients();

    // process server
    Net_ProcessServers();
}

PacketReceiver::PacketReceiver()
{
    Socket = 0;
}

PacketReceiver::~PacketReceiver()
{
    Queue.clear();
}

void PacketReceiver::Connect(SOCKET socket)
{
    Socket = socket;
}

bool PacketReceiver::Receive(uint32_t version)
{
    if(!Socket) return false;

    Packet pack;
    pack.Reset();

    if(!Queue.size()) Queue.push_back(pack);

    int zz = SOCK_ReceivePacket(Socket, pack, version);

    if(zz == SERR_TIMEOUT) return true;
    else if(zz == SERR_CONNECTION_LOST) return false;

    uint8_t* data = NULL;
    uint32_t size;
    pack.GetAllData(data, size);
    Queue.back().AppendData(data, size);
    delete[] data;

    if(zz == 0)
    {
        // create "next" packet
        Packet pack2;
        pack2.Reset();
        Queue.push_back(pack2);
    }

    return true;
}

bool PacketReceiver::GetPacket(Packet& pack)
{
    if(!Socket) return false;
    if(Queue.size() <= 1) return false;

    Packet pck2 = Queue.front();

    pack = pck2;
    Queue.erase(Queue.begin());

    return true;
}
