#ifndef CHARACTER_HPP_INCLUDED
#define CHARACTER_HPP_INCLUDED

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
#include <map>

struct sEffect
{
    uint32_t Id, Id2;
    uint32_t Value, Value2;
};

struct sItem
{
    uint32_t Id;
    uint32_t Price;
    bool IsMagic;
    uint32_t Count;
    std::vector<sEffect> Effects;
};

class Character
{
    public:
        uint32_t
            MonstersKills = 0,
            PlayersKills = 0,
            Frags = 0,
            Deaths = 0,
            Money = 0,
            Spells = 0,
            ActiveSpell = 0,
            ExpFireBlade = 0,
            ExpWaterAxe = 0,
            ExpAirBludgeon = 0,
            ExpEarthPike = 0,
            ExpAstralShooting = 0,
            Id1 = 0, Id2 = 0, HatId = 0;
        uint8_t
            MainSkill = 0,
            Flags = 0,
            Color = 0,
            Picture = 0,
            Body = 0,
            Reaction = 0,
            Mind = 0,
            Spirit = 0,
            Sex = 0;
        std::string
            Nick, Clan;
        std::vector<sItem>
            Bag, Dress;

        bool Bad = false;
        std::string BadString;

        void DecryptSection(char* buf, uint32_t len, uint32_t key);
        void LoadFromFile(std::string filename);
        void LoadFromBuffer(char* buf, uint32_t len);
        void Error(std::string);
        // сохранение не используется

        char* Section55555555 = nullptr;
        uint32_t Size55555555 = 0;
};

#endif // CHARACTER_HPP_INCLUDED
