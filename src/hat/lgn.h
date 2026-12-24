#pragma once

#include <string>
#include <fstream>
#include <vector>

#include "CCharacter.h"
#include "core/server_id.h"

struct RawCharacter
{
    uint32_t Id1 = 0;
    uint32_t Id2 = 0;

    uint32_t Size = 0;
    char* Data = nullptr;

    bool IsCreated = false;
    std::string CreatedName;
    uint8_t CreatedBody = 0, CreatedReaction = 0, CreatedMind = 0, CreatedSpirit = 0;
    uint8_t CreatedPicture = 0, CreatedSex = 0;
};

class Login
{
    public:
        ~Login();

        uint32_t Signature = 0;
        std::string Password;
        bool Banned = false;
        bool Locked = false;
        bool GM = false;

        uint32_t HatID = 0;
        ServerIDType ServerID = UNDEFINED;
        uint32_t LockedID1 = 0;
        uint32_t LockedID2 = 0;

        uint32_t LockedSID1 = 0; // ???
        uint32_t LockedSID2 = 0; // ???

        std::vector<CCharacter> Characters;
        std::vector<RawCharacter> RawCharacters;
        bool LoadFromFile(std::string name);
        void SaveToFile(std::string name);
};
