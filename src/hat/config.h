#ifndef CONFIG_HPP_INCLUDED
#define CONFIG_HPP_INCLUDED

#include <cstdint>
#include <string>
#include <vector>

#define GAMEMODE_Cooperative 0
#define GAMEMODE_Arena 3
#define GAMEMODE_Softcore 2
#define GAMEMODE_Sandbox 4
#define GAMEMODE_Campaign 5

namespace Config
{
    extern std::string ControlDirectory;
    extern uint32_t ControlRescanDelay;
    extern std::string LogFile;
    extern uint32_t LogLevel;
    extern bool UseSHA1;
    extern bool AutoRegister;
    extern uint32_t HatID;
    extern uint32_t HatIDSoftcore;
    extern uint32_t HatIDSandbox;
    extern uint32_t HatIDCampaign;

    extern std::string HatAddress;
    extern uint16_t HatPort;
    extern std::string IHatAddress;
    extern uint16_t IHatPort;
    extern uint32_t ProtocolVersion;
    extern uint32_t AcceptBacklog;
    extern uint32_t SendTimeout;
    extern uint32_t RecvTimeout;
    extern uint32_t ClientTimeout;
    extern uint32_t ClientActiveTimeout;
    extern uint32_t LoginMaxFailedAttempts;
    extern uint32_t LoginBanSeconds;
    extern uint32_t LoginFailureWindowSeconds;

    extern std::string PathPlayernum;
    extern std::string PathStatus;

    extern std::string SqlType;
    extern std::string SqlAddress;
    extern unsigned short SqlPort;
    extern std::string SqlLogin;
    extern std::string SqlPassword;
    extern std::string SqlDatabase;

    extern bool UseFirewall;
    extern std::string AccessLog;
    extern std::string ErrorLog;

    extern std::vector<uint32_t> ExecutableCRC;
    extern std::vector<uint32_t> LibraryCRC;
    extern std::vector<uint32_t> PatchCRC;
    extern std::vector<uint32_t> WorldCRC;
    //extern std::vector<uint32_t> GraphicsCRC;

    extern bool ReportDatabaseErrors;
    extern bool RestoreRelicsOnStartup;

    extern std::string OnlineLog;
    extern std::string BaseDir;
    extern std::string IpFilterFile;
}

bool ReadConfig(std::string filename);

#endif // CONFIG_HPP_INCLUDED
