#ifndef LISTENER_HPP_INCLUDED
#define LISTENER_HPP_INCLUDED

#include <string>
#include <vector>
#include "socket.h"

class PacketReceiver
{
    public:
        PacketReceiver();
        ~PacketReceiver();

        void Connect(SOCKET sock);
        bool Receive(uint32_t version);

        bool GetPacket(ByteStream& pack);

    private:
        std::vector<ByteStream> Queue;

        SOCKET Socket;
};

void Net_Init();
bool Net_InitEx(bool init_winsock, std::string* error_out = nullptr);
void Net_Quit();
void Net_Listen();

#endif // LISTENER_HPP_INCLUDED
