#include "CCharacter.h"
#include "core/a2c_codec.h"
#include <ctime>
#include <cstdlib>
#include "core/platform_compat.h"
#include "utils.h"

CCharacter::CCharacter()
{
    Retarded = false;
    Dress.UnknownValue0 = 0;
    Dress.UnknownValue1 = 0;
    Dress.UnknownValue2 = 0;
    Dress.Items.resize(12);
    for(std::vector<CItem>::iterator it = Dress.Items.begin(); it != Dress.Items.end(); ++it)
    {
        CItem& item = (*it);
        item.Id = 0;
        item.Count = 1;
        item.IsMagic = false;
        item.Price = 0;
        item.Effects.clear();
    }
}

CCharacter::~CCharacter()
{
    Dress.Items.clear();
}

bool CCharacter::LoadFromBuffer(const void* data, uint32_t size)
{
    if (data == nullptr || size < 4) {
        return false;
    }
    BinaryStream stream;
    stream.SetAllData(static_cast<const uint8_t*>(data), size);
    return this->LoadFromStream(stream);
}

bool CCharacter::LoadFromStream(BinaryStream& fil)
{
    fil.Seek(0);
    if (fil.GetLength() < 4 || fil.ReadUInt32() != 0x04507989) {
        return false; // invalid signature
    }

    BinaryStream csec;

    while (!fil.EndOfStream())
    {
        if (fil.GetLength() - fil.GetPosition() < 16) {
            return false;
        }
        uint32_t ssig = fil.ReadUInt32(),
                 ssiz = fil.ReadUInt32(),
                 skey = fil.ReadUInt32(),
                 scrc = fil.ReadUInt32();
        skey = (skey & 0xFFFF0000) >> 16;

        switch(ssig)
        {
            case 0xAAAAAAAA: // base info
            {
                if (!csec.LoadFromStream(fil, ssiz)) return false;
                CryptSection(csec, skey);
                if(StreamCRC(csec) != scrc) return false;
                csec.Seek(0);
                Id1 = csec.ReadUInt32();
                Id2 = csec.ReadUInt32();
                HatId = csec.ReadUInt32();
                std::string rawnick = csec.ReadFixedString(32);
                size_t splw = rawnick.find('|');
                if(splw != std::string::npos)
                {
                    Nick = rawnick;
                    Clan = rawnick;
                    Nick.erase(splw);
                    Clan.erase(0, splw+1);
                }
                else
                {
                    Nick = rawnick;
                    Clan = "";
                }
                Sex = csec.ReadUInt8();
                Picture = csec.ReadUInt8();
                MainSkill = csec.ReadUInt8();
                Flags = csec.ReadUInt8();
                Color = csec.ReadUInt8();
                UnknownValue1 = csec.ReadUInt8();
                UnknownValue2 = csec.ReadUInt8();
                UnknownValue3 = csec.ReadUInt8();
                csec.Reset();
                break;
            }
            case 0x41392521: // stats info
            {
                a2c_codec::StatsRecord rec = {};
                auto read_fn = [](void* ctx, void* dst, size_t n) -> bool {
                    BinaryStream* s = static_cast<BinaryStream*>(ctx);
                    if (s->GetLength() - s->GetPosition() < n) {
                        return false;
                    }
                    s->GetData(static_cast<uint8_t*>(dst), static_cast<uint32_t>(n));
                    return true;
                };
                if (!a2c_codec::DecodeStatsSection(read_fn, &fil, static_cast<uint16_t>(skey), &rec)) {
                    return false;
                }
                MonstersKills = rec.monster_kills;
                PlayersKills = rec.player_kills;
                Frags = rec.frags;
                Deaths = rec.deaths;
                Money = rec.money;
                Body = rec.body;
                Reaction = rec.reaction;
                Mind = rec.mind;
                Spirit = rec.spirit;
                Spells = rec.spells;
                ActiveSpell = rec.active_spell;
                ExpFireBlade = rec.experience[0];
                ExpWaterAxe = rec.experience[1];
                ExpAirBludgeon = rec.experience[2];
                ExpEarthPike = rec.experience[3];
                ExpAstralShooting = rec.experience[4];
                if (StreamCRC2() != scrc) {
                    return false;
                }
                break;
            }
            case 0x3A5A3A5A: // bag
                if (!csec.LoadFromStream(fil, ssiz)) return false;
                CryptSection(csec, skey);
                if(StreamCRC(csec) != scrc) return false;
                if(!Bag.LoadFromStream(csec)) return false;
                csec.Reset();
                break;
            case 0xDE0DE0DE: // dress
                if (!csec.LoadFromStream(fil, ssiz)) return false;
                CryptSection(csec, skey);
                if(StreamCRC(csec) != scrc) return false;
                if(!Dress.LoadFromStream(csec)) return false;
                csec.Reset();
                break;
            case 0x40A40A40: // unknown 1
                if (!Section40A40A40.LoadFromStream(fil, ssiz)) return false;
                CryptSection(Section40A40A40, skey);
                if(StreamCRC(Section40A40A40) != scrc) return false;
                break;
            case 0x55555555: // unknown 2
                if (!Section55555555.LoadFromStream(fil, ssiz)) return false;
                CryptSection(Section55555555, skey);
                if(StreamCRC(Section55555555) != scrc) return false;
                break;
            default:
                if (!csec.LoadFromStream(fil, ssiz)) return false;
                CryptSection(csec, skey);
                if(StreamCRC(csec) != scrc) return false;
                csec.Reset();
                break;
        }
    }

    return true;
}

bool CCharacter::SaveToStream(BinaryStream& fil)
{
    fil.Reset();
    fil.WriteUInt32(0x04507989);

    BinaryStream csec;
    // first, write 0xAAAAAAAA section (base info)
    csec.WriteUInt32(Id1);
    csec.WriteUInt32(Id2);
    csec.WriteUInt32(HatId);
    csec.WriteFixedString(GetFullName(), 32);
    csec.WriteUInt8(Sex);
    csec.WriteUInt8(Picture);
    csec.WriteUInt8(MainSkill);
    csec.WriteUInt8(Flags);
    csec.WriteUInt8(Color);
    csec.WriteUInt8(UnknownValue1);
    csec.WriteUInt8(UnknownValue2);
    csec.WriteUInt8(UnknownValue3);
    uint16_t key = GenerateKey();
    uint32_t crc = StreamCRC(csec);
    CryptSection(csec, key);
    SaveSection(fil, 0xAAAAAAAA, key, crc, csec);
    csec.Reset();

    // write 0x55555555 section (extended monster kills)
    csec.LoadFromStream(Section55555555, Section55555555.GetLength());
    key = GenerateKey(key);
    crc = StreamCRC(csec);
    CryptSection(csec, key);
    SaveSection(fil, 0x55555555, key, crc, csec);
    csec.Reset();

    // write 0x40A40A40 section (unknown 1)
    // ONLY IF PRESENT
    // create zero section
    //csec.LoadFromStream(Section40A40A40, Section40A40A40.GetLength());
    for(uint32_t i = 0; i < 9; i++)
    {
        csec.WriteUInt16(0);
        csec.WriteUInt16(0);
        csec.WriteUInt32(0);
    }
    key = GenerateKey(key);
    crc = StreamCRC(csec);
    CryptSection(csec, key);
    SaveSection(fil, 0x40A40A40, key, crc, csec);
    csec.Reset();

    // write 0xDE0DE0DE section (dress)
    if(!Dress.SaveToStream(csec, true)) return false;
    key = GenerateKey(key);
    crc = StreamCRC(csec);
    CryptSection(csec, key);
    SaveSection(fil, 0xDE0DE0DE, key, crc, csec);
    csec.Reset();

    // write 0x41392521 section (stats info)
    key = GenerateKey(key);
    a2c_codec::StatsRecord rec = {};
    rec.monster_kills = MonstersKills;
    rec.player_kills = PlayersKills;
    rec.frags = Frags;
    rec.deaths = Deaths;
    rec.money = Money;
    rec.body = Body;
    rec.reaction = Reaction;
    rec.mind = Mind;
    rec.spirit = Spirit;
    rec.spells = Spells;
    rec.active_spell = ActiveSpell;
    rec.experience = {ExpFireBlade, ExpWaterAxe, ExpAirBludgeon, ExpEarthPike, ExpAstralShooting};
    std::vector<uint8_t> encoded_stats;
    a2c_codec::EncodeStatsSection(rec, key, nullptr, &encoded_stats);
    csec.WriteBytes(encoded_stats.data(), encoded_stats.size());
    SaveSection(fil, 0x41392521, key, a2c_codec::CalcStatsChecksum(rec), csec);
    csec.Reset();

    // write 0x3A5A3A5A section (bag)
    if(!Bag.SaveToStream(csec, false)) return false;
    key = GenerateKey(key);
    crc = StreamCRC(csec);
    CryptSection(csec, key);
    SaveSection(fil, 0x3A5A3A5A, key, crc, csec);
    csec.Reset();

    return true;
}

bool CCharacter::LoadFromFile(std::string filename)
{
    BinaryStream stream;
    if(!stream.LoadFromFile(filename)) return false;
    return LoadFromStream(stream);
}

bool CCharacter::SaveToFile(std::string filename)
{
    BinaryStream stream;
    if(!SaveToStream(stream)) return false;
    return stream.SaveToFile(filename);
}

uint16_t CCharacter::GenerateKey(uint16_t prev)
{
    if(!prev) A2Srand(static_cast<uint32_t>(time(NULL)));
    else A2Srand(prev);

    return static_cast<uint16_t>(A2Rand());
}

uint32_t CCharacter::StreamCRC2()
{
    a2c_codec::StatsRecord rec = {};
    rec.monster_kills = MonstersKills;
    rec.player_kills = PlayersKills;
    rec.frags = Frags;
    rec.deaths = Deaths;
    rec.money = Money;
    rec.body = Body;
    rec.reaction = Reaction;
    rec.mind = Mind;
    rec.spirit = Spirit;
    rec.spells = Spells;
    rec.active_spell = ActiveSpell;
    rec.experience = {ExpFireBlade, ExpWaterAxe, ExpAirBludgeon, ExpEarthPike, ExpAstralShooting};
    return a2c_codec::CalcStatsChecksum(rec);
}

uint32_t CCharacter::StreamCRC(BinaryStream& stream)
{
    const std::vector<uint8_t>& buf = stream.GetBuffer();
    return a2c_codec::CalcChecksum(buf.data(), buf.size());
}

void CCharacter::SaveSection(BinaryStream& file, uint32_t magic, uint16_t key, uint32_t crc, BinaryStream& section)
{
    uint32_t ssig = magic;
    uint32_t ssiz = section.GetLength();
    uint32_t skey = (uint32_t)(key << 16) & 0xFFFF0000;
    uint32_t scrc = crc;

    file.WriteUInt32(ssig);
    file.WriteUInt32(ssiz);
    file.WriteUInt32(skey);
    file.WriteUInt32(scrc);
    section.SaveToStream(file);
}

void CCharacter::CryptSection(BinaryStream& section, uint16_t key)
{
    std::vector<uint8_t>& data = section.GetBuffer();
    a2c_codec::CryptSection(data.data(), data.size(), key);
}

bool CItemList::LoadFromStream(BinaryStream& stream)
{
    Items.clear();
    stream.Seek(0);
    UnknownValue0 = stream.ReadUInt8();
    UnknownValue1 = stream.ReadUInt8();
    UnknownValue2 = stream.ReadUInt8();

    stream.Seek(9);
    while(!stream.EndOfStream())
    {
        CItem item;
        item.Id = stream.ReadUInt16();
        uint8_t b000 = stream.ReadUInt8();
        if((b000 & 0x80) == 0x80)
        {
            item.Count = b000 - 0x80;
            item.IsMagic = false;
            item.Price = 0;
            item.Effects.clear();
            Items.push_back(item);
        }
        else if((b000 & 0x20) == 0x20)
        {
            uint8_t effsz = b000 & 0x0F;
            item.Price = stream.ReadUInt32();
            item.IsMagic = true;
            item.Count = 1;
            item.Effects.clear();
            for(uint8_t i = 0; i < effsz; i++)
            {
                CEffect effect;
                effect.Id1 = stream.ReadUInt8();
                effect.Value1 = stream.ReadUInt8();
                effect.Id2 = 0;
                effect.Value2 = 0;
                if(effect.Id1 == 0x29 || (effect.Id1 >= 0x2C && effect.Id1 <= 0x30))
                {
                    effect.Id2 = stream.ReadUInt8();
                    effect.Value2 = stream.ReadUInt8();
                    effsz -= 1;
                }
                item.Effects.push_back(effect);
            }
            Items.push_back(item);
        }
        else if(!b000)
        {
            item.Count = (uint32_t)stream.ReadUInt16();
            item.IsMagic = false;
            item.Price = 0;
            item.Effects.clear();
            Items.push_back(item);
        }
        else return false;
    }

    return true;
}

bool CItemList::SaveToStream(BinaryStream& stream, bool min_format)
{
    stream.Seek(0);
    for(std::vector<CItem>::iterator it = Items.begin(); it != Items.end(); ++it)
    {
        CItem& item = (*it);
        stream.WriteUInt16(item.Id);

        if(item.IsMagic)
        {
            uint8_t ec = 0;
            for(std::vector<CEffect>::iterator jt = item.Effects.begin(); jt != item.Effects.end(); ++jt)
            {
                CEffect& effect = (*jt);
                ec++;
                if(effect.Id1 == 0x29 || (effect.Id1 >= 0x2C && effect.Id1 <= 0x30))
                    ec++;
            }

            if(ec > 0x0F) return false;
            stream.WriteUInt8(ec | 0x20);
            stream.WriteUInt32(item.Price);

            for(std::vector<CEffect>::iterator jt = item.Effects.begin(); jt != item.Effects.end(); ++jt)
            {
                CEffect& effect = (*jt);
                stream.WriteUInt8(effect.Id1);
                stream.WriteUInt8(effect.Value1);
                if(effect.Id1 == 0x29 || (effect.Id1 >= 0x2C && effect.Id1 <= 0x30))
                {
                    stream.WriteUInt8(effect.Id2);
                    stream.WriteUInt8(effect.Value2);
                }
            }
        }
        else if(item.Count <= 0x3F)
        {
            stream.WriteUInt8(item.Count | 0x80);
        }
        else
        {
            stream.WriteUInt8(0);
            stream.WriteUInt16(item.Count);
        }
    }

    stream.Seek(0);
    uint32_t siz = stream.GetLength();
    stream.WriteUInt8(0);
    stream.WriteUInt8(0);
    if(!min_format) stream.WriteUInt8(0);
    else stream.WriteUInt8(static_cast<uint8_t>(Items.size() * 3 + 4));
    if(!min_format) stream.WriteUInt16(static_cast<uint16_t>(Items.size()));
    else stream.WriteUInt16(0);
    stream.WriteUInt16(0);
    stream.WriteUInt16(siz);

    return true;
}

std::string CCharacter::GetFullName() const
{
    if(Clan.length()) return Nick + "|" + Clan;
    else return Nick;
}
