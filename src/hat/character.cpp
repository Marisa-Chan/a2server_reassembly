#include <cstdio>
#include <cstring>
#include <fstream>
#include "core/fs_util.h"
#include "character.h"

void Character::LoadFromBuffer(char* buf, uint32_t len)
{
    if (buf == nullptr || len < 4) {
        this->Error("INVALID_CHARACTER");
        return;
    }
    uint32_t sig = 0;
    std::memcpy(&sig, buf, sizeof(sig));
    if(sig != 0x04507989u)
    {
        this->Error("INVALID_CHARACTER");
        return;
    }

    auto read_u32 = [buf](uint32_t& pos) -> uint32_t {
        uint32_t v = 0;
        std::memcpy(&v, buf + pos, sizeof(v));
        pos += 4;
        return v;
    };

    uint32_t p = 4;
    while (p <= len && len - p >= 16)
    {
        uint32_t ssig = read_u32(p);
        uint32_t ssiz = read_u32(p);
        uint32_t skey = read_u32(p) >> 0x10; // особенности использования
        p += 4;

        switch(ssig)
        {
            case 0xAAAAAAAAu: // main
            {
                if (ssiz > len - p || len - p < 52) {
                    this->Error("TRUNCATED_SECTION");
                    return;
                }
                this->DecryptSection(p + buf, ssiz, skey);
                this->Id1 = read_u32(p);
                this->Id2 = read_u32(p);
                this->HatId = read_u32(p);
                char nickname[33]; // всегда ровно 32 символа
                std::memcpy(nickname, p + buf, 32); p += 32;
                nickname[32] = 0;
                std::string tmpn = nickname;
                size_t cpos = tmpn.find_first_of('|');
                if(cpos != std::string::npos)
                {
                    this->Nick = tmpn;
                    this->Nick.erase(cpos);
                    this->Clan = tmpn;
                    this->Clan.erase(0, cpos+1);
                }
                else
                {
                    this->Nick = tmpn;
                    this->Clan = "";
                }
                this->Sex = static_cast<uint8_t>(buf[p++]);
                this->Picture = static_cast<uint8_t>(buf[p++]);
                this->MainSkill = static_cast<uint8_t>(buf[p++]);
                this->Flags = static_cast<uint8_t>(buf[p++]);
                this->Color = static_cast<uint8_t>(buf[p++]);

                p += 3; // align?
                break;
            }
            case 0x41392521u: // info
            {
                uint32_t pad_count = 0;
                static const uint32_t pad_bits[] = {
                    0x0001, 0x0002, 0x0004, 0x0008, 0x0010,
                    0x0020, 0x0040, 0x0080, 0x0100, 0x4000,
                    0x2000, 0x0200, 0x0400, 0x0800, 0x1000, 0x2000
                };
                for (uint32_t bit : pad_bits) {
                    if (skey & bit) {
                        pad_count++;
                    }
                }
                if (len - p < 52 + pad_count) {
                    this->Error("TRUNCATED_SECTION");
                    return;
                }
                if(skey & 0x0001) p++;
                this->MonstersKills = read_u32(p) ^ 0x01529251u;
                if(skey & 0x0002) p++;
                this->PlayersKills = read_u32(p) + this->MonstersKills * 5u + 0x13141516u;
                if(skey & 0x0004) p++;
                this->Frags = read_u32(p) + this->PlayersKills * 7u + 0x00ABCDEFu;
                if(skey & 0x0008) p++;
                this->Deaths = read_u32(p) ^ 0x17FF12AAu;
                if(skey & 0x0010) p++;
                this->Money = read_u32(p) + this->MonstersKills * 3u - 0x21524542u;
                if(skey & 0x0020) p++;
                this->Body = static_cast<uint8_t>((static_cast<uint8_t>(buf[p++]) + this->Money * 0x11u + this->MonstersKills * 0x13u) & 0xFFu);
                if(skey & 0x0040) p++;
                this->Reaction = static_cast<uint8_t>((static_cast<uint8_t>(buf[p++]) + this->Body * 3u) & 0xFFu);
                if(skey & 0x0080) p++;
                this->Mind = static_cast<uint8_t>((static_cast<uint8_t>(buf[p++]) + this->Body + this->Reaction * 5u) & 0xFFu);
                if(skey & 0x0100) p++;
                this->Spirit = static_cast<uint8_t>((static_cast<uint8_t>(buf[p++]) + this->Body * 7u + this->Mind * 9u) & 0xFFu);
                if(skey & 0x4000) p++;
                this->Spells = read_u32(p) - 0x10121974u;
                if(skey & 0x2000) p++;
                this->ActiveSpell = read_u32(p); // !
                if(skey & 0x0200) p++;
                this->ExpFireBlade = read_u32(p) ^ 0xDADEDADEu;
                if(skey & 0x0400) p++;
                this->ExpWaterAxe = read_u32(p) - this->ExpFireBlade * 0x771u;
                if(skey & 0x0800) p++;
                this->ExpAirBludgeon = read_u32(p) - this->ExpWaterAxe * 0x771u;
                if(skey & 0x1000) p++;
                this->ExpEarthPike = read_u32(p) - this->ExpAirBludgeon * 0x771u;
                if(skey & 0x2000) p++;
                this->ExpAstralShooting = read_u32(p) - this->ExpEarthPike * 0x771u;

                // end?
                // end.
                break;
            }
            case 0x55555555u: // Per-monster kill stats.
            case 0x40A40A40u: // unknown; client info?
            case 0x3A5A3A5Au: // bag
            case 0xDE0DE0DEu: // dress
            {
                if (ssiz > len - p) {
                    return;
                }
                p += ssiz;
                break;
            }
            case 0:
            {
                return;
            }
            default: // wtf?
            {
                this->Error("STRANGE_SECTION");
                return;
            }
        }
    }
}

void Character::LoadFromFile(std::string filename)
{
    uint32_t filelen;
    std::ifstream f_temp(FsResolvePath(filename).c_str(), std::ios::in | std::ios::binary);

    if(!f_temp.is_open())
    {
        this->Error("FILE_NOT_FOUND");
        return;
    }

    f_temp.seekg(0, std::ios::end);
    filelen = static_cast<uint32_t>(f_temp.tellg());
    f_temp.seekg(0, std::ios::beg);
    char* buf = (char*)malloc(filelen);
    f_temp.read((char*)buf, filelen);
    f_temp.close();
    this->LoadFromBuffer(buf, filelen);
    free(buf);
}

void Character::Error(std::string err)
{
    this->BadString = err;
    this->Bad = true;
}

void Character::DecryptSection(char* buf, uint32_t len, uint32_t key)
{
    uint32_t k = key | (key << 0x10);
    for (uint32_t i = 0; i < len; i++)
    {
        buf[i] = static_cast<char>((static_cast<uint8_t>(k >> 0x10) ^ static_cast<uint8_t>(buf[i])) & 0xFFu);
        k = (k << 1);
		if((i & 0x0F) == 0x0F) k |= key;
    }
}
