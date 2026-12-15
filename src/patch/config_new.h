#pragma once

// Tangar server configuration surface, ported from srvmgr/config_new.h.
// The runtime knobs behind most A2TANGAR_HAT features; parsed from
// server.cfg by ReadConfig (config_new.cpp), which in the patched binary
// replaces the stock config parser (imp_ParseConfig takeover @ 0x4F7188).

#include <stdint.h>
#include <string>
#include <vector>

struct MainCharacterParameters {
    uint8_t Body, Reaction, Mind, Spirit;
    uint8_t ResistFire, ResistWater, ResistAir, ResistEarth, ResistAstral;
};

enum ServerIDType {
    UNDEFINED = 0,
    EASY = 1,
    KIDS = 2,
    NIVAL = 3,
    MEDIUM = 4,
    HARD = 5,
    NIGHTMARE = 6,
    QUEST_T1 = 7,
    QUEST_T2 = 8,
    QUEST_T3 = 9,
    QUEST_T4 = 10,
};

struct PatchConfig {
    unsigned long max_skill = 110;              // Vanilla (V): 100; SOFTCORE default
    unsigned long max_exp_on_skill = 35742360;  // V: 13779612

    uint32_t ExceptionCount = 0;

    uint32_t LogMode = 0x0000000Fu; // SVL_ALL
    std::string LogFile = "server.log";

    std::string ChrBase = "chr\\";

    ServerIDType ServerID = UNDEFINED;

    bool ServerStarted = false;

    std::string CurrentMapName = "N/A";
    std::string CurrentMapTitle = "N/A";

    uint32_t ServerFlags = 0;
    bool MapLoaded = false;
    uint32_t ProtocolVersion = 7;

    uint32_t MaxPaletteAllowed = 16;

    std::string SqlAddress = "127.0.0.1";
    uint16_t SqlPort = 3306;
    std::string SqlLogin = "root";
    std::string SqlPassword;
    std::string SqlDatabase = "logins";

    uint32_t ServerCaps = 0;
    uint32_t GameMode = 0;

    bool Suspended = false;
    uint32_t OriginalTime = 0;
    uint32_t MaxPlayers = 16;

    std::vector<std::string> Includes;

    std::string ControlDirectory = "ctl";
    std::string ServerStateFile = "server_state.dat";
    std::string ResourceDir;
    std::string WorldRes;

    bool ExitingCleanly = false;

    double DeathExpMult = 1.0;
    double KilledExpMult = 1.0;
    double PKExpMult = 1.0;
    double RespawnExpMult2 = 0.9;

    float InventoryDropProbability = 1.0f;
    float WearDropProbability = 1.0f;

    MainCharacterParameters WarriorMaleMaxParameters = { 52, 50, 48, 46, 100, 100, 100, 100, 100 };
    MainCharacterParameters WarriorFemaleMaxParameters = { 50, 52, 46, 48, 100, 100, 100, 100, 100 };
    MainCharacterParameters MageMaleMaxParameters = { 48, 46, 52, 50, 100, 100, 100, 100, 100 };
    MainCharacterParameters MageFemaleMaxParameters = { 46, 48, 50, 52, 100, 100, 100, 100, 100 };

    uint32_t MinQuestReward = 250;
    uint32_t MaxQuestReward = 16383000;

    uint32_t QuestRollInterval = 0x78;
    float mage_pvp_dmg_factor = 1.0f;
    int16_t max_pvp_dmg = 100;
    float shop_potions_factor = 1.0f;
    bool server_rotate_maps = true;
    bool shuffle_maps = true;
    bool server_restart_on_map_change = true;

    bool AllowOnlyOneQuest_KillNMonsters = false;
    bool AllowOnlyOneQuest_KillTheMonster = false;
    bool AllowOnlyOneQuest_KillTheGroup = false;
    bool AllowQuestFilters = false;

    std::string IPAddress = "0.0.0.0";
    uint16_t IPAddressP = 8001;

    std::string IPAddress2 = "0.0.0.0";
    uint16_t IPAddress2P = 8002;

    std::string HatAddress = "127.0.0.1";
    uint16_t HatAddressP = 7999;

    uint32_t CheatsAdditionalRights = 0;
};

int ReadConfig(const char* filename);
uint32_t ParseFlags(std::string flags_str);
