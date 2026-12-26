#include "player_file.h"
#include "core/a2c_codec.h"
#ifdef A2CLIENT
#include "patch/stats_level.h"
#endif
#ifndef A2CLIENT
#include "patch/config_new.h"
#include "patch/flags.h"
#include "patch/tangar_log.h"
#endif
#ifdef A2TANGAR_HAT
#include "patch/config_new.h"
#ifndef A2CLIENT
#include "patch/flags.h"
#include "patch/tangar_log.h"
#endif
#endif

#include <cstring>
#include <vector>

#include "core/dir_finder.h"
#include "director.h"
#include "file.h"
#include "game_app.h"
#include "packet.h"
#ifdef A2CLIENT
#include "main_window.h"
#endif


// 4f535e (client: 4f68dd)
void __cdecl DecryptEncryptedData(uint8_t* data, int32_t size, uint16_t key) {
    if (size > 0) {
        a2c_codec::CryptSection(data, static_cast<size_t>(size), key);
    }
}

// 4f5308 (client: 4f6887)
uint32_t __cdecl CalcChecksum(uint8_t* data, int32_t size) {
    if (size <= 0) {
        return 0;
    }
    return a2c_codec::CalcChecksum(data, static_cast<size_t>(size));
}


namespace {

constexpr uint32_t kPlayerFileMagic = player_file::A2C_MAGIC;
constexpr int32_t kKillStatsSize = 0x0A00;


// split from 4f53ea (client: 4f6969)
void WriteEncryptedSection(BinaryFile& file, uint32_t tag, uint8_t* data, uint32_t size) {
    PlayerFileSectionHeader header = {};
    header.tag = tag;
    header.size = size;
    header.key = GetRandS16(0x7FFF);
    header.checksum = CalcChecksum(data, size);

    DecryptEncryptedData(data, size, header.key);
    file.Write(&header, sizeof(header));
    file.Write(data, size);

    // What's the point of this? Remove the unencrypted bytes from memory?
    DecryptEncryptedData(data, size, header.key);
}

// split from 4f53ea (client: 4f6969)
uint8_t* GetPacketPayload(PacketUnitStateVec* packet) {
    return reinterpret_cast<uint8_t*>(&packet->building_id);
}

// split from 4f53ea (client: 4f6969)
uint32_t GetPacketPayloadSize(const PacketUnitStateVec* packet) {
    return packet->data_size + 9;
}

// split from 4f53ea (client: 4f6969)
void WriteStatsSection(BinaryFile& file, FileSectionStats* stats) {
    PlayerFileSectionHeader header = {};
    header.tag = player_file::SEC_STATS;
    header.key = GetRandS16(0x7FFF);
    header.size = sizeof(FileSectionStats);
    for (int32_t bit = 0; bit < 16; bit++) {
        if ((header.key & (1u << bit)) != 0) {
            header.size += 1;
        }
    }
    header.checksum = CalcChecksum(reinterpret_cast<uint8_t*>(stats), sizeof(FileSectionStats));

    a2c_codec::StatsRecord rec = {};
    rec.monster_kills = stats->monster_kills;
    rec.player_kills = stats->player_kills;
    rec.frags = stats->frags;
    rec.deaths = stats->deaths;
    rec.money = stats->money;
    rec.body = stats->body;
    rec.reaction = stats->reaction;
    rec.mind = stats->mind;
    rec.spirit = stats->spirit;
    rec.spells = stats->spells;
    rec.active_spell = stats->active_spell;
    rec.experience = stats->experience;

    ByteStream encoded;
    a2c_codec::EncodeStatsSection(
        rec,
        header.key,
        []() -> uint8_t { return static_cast<uint8_t>(GetRandS16(0xFF)); },
        &encoded);

    file.Write(&header, sizeof(header));
    file.Write(encoded.GetBuffer().data(), encoded.GetLength());
}

// split from 4f62e6 (client: 4f7585)
bool ReadDecryptAndVerify(BinaryFile& file, const PlayerFileSectionHeader& header, uint8_t* buffer, size_t max_size) {
    if (header.size > max_size) {
        return false;
    }
    file.Read(buffer, header.size);
    DecryptEncryptedData(buffer, header.size, header.key);
    return CalcChecksum(buffer, header.size) == static_cast<int32_t>(header.checksum);
}

// split from 4f62e6 (client: 4f7585)
bool ReadStatsSection(BinaryFile& file, const PlayerFileSectionHeader& header) {
    const size_t encoded_size = a2c_codec::EncodedStatsSize(header.key);
    uint8_t raw[a2c_codec::kMaxEncodedStatsSize];
    if (file.Read(raw, static_cast<uint32_t>(encoded_size)) != encoded_size) {
        return false;
    }

    ByteStream stream;
    stream.SetAllData(raw, static_cast<uint32_t>(encoded_size));

    a2c_codec::StatsRecord rec = {};
    if (!a2c_codec::DecodeStatsSection(stream, header.key, &rec)) {
        return false;
    }

    FileSectionStats& stats_buf = g_Director->player_file.stats_buf;
    stats_buf.monster_kills = rec.monster_kills;
    stats_buf.player_kills = rec.player_kills;
    stats_buf.frags = rec.frags;
    stats_buf.deaths = rec.deaths;
    stats_buf.money = rec.money;
    stats_buf.body = rec.body;
    stats_buf.reaction = rec.reaction;
    stats_buf.mind = rec.mind;
    stats_buf.spirit = rec.spirit;
    stats_buf.spells = rec.spells;
    stats_buf.active_spell = rec.active_spell;
    stats_buf.experience = rec.experience;

    return CalcChecksum(reinterpret_cast<uint8_t*>(&stats_buf), sizeof(FileSectionStats)) == header.checksum;
}

// split from 4f62e6 (client: 4f7585)
bool ReadCompressedKillStats(BinaryFile& file, const PlayerFileSectionHeader& header) {
    if (header.size < 4 || header.size > sizeof(g_Director->player_file.compressed_buf)) {
        return false;
    }
    uint8_t* compressed_buf = g_Director->player_file.compressed_buf;
    file.Read(compressed_buf, header.size);
    DecryptEncryptedData(compressed_buf, header.size, header.key);
    if (CalcChecksum(compressed_buf, header.size) != header.checksum) {
        return false;
    }

    return a2c_codec::DecompressKillStats(
        compressed_buf,
        header.size,
        g_Director->player_file.kill_stats_buf,
        sizeof(g_Director->player_file.kill_stats_buf));
}

// split from 4f53ea (client: 4f6969)
void WriteKillStatsSection(BinaryFile& file, uint8_t* kill_stats) {
    ByteStream compressed;
    a2c_codec::CompressKillStats(kill_stats, kKillStatsSize, &compressed);
    WriteEncryptedSection(file, player_file::SEC_KILL_STATS, compressed.GetBuffer().data(),
                          compressed.GetLength());
}

} // namespace


// Stats section from the most recent ParsePlayerFile call (client 0x6995a8 twin).
// Outside the anonymous namespace so the Tangar client patch can reach it.
FileSectionStats* GetParsedPlayerStats() {
    return &g_Director->player_file.stats_buf;
}

// 4f53ea (client: 4f6969)
int32_t __cdecl WritePlayerFile(const char* filename, FileSectionBasicInfo* basic_info, FileSectionStats* stats, uint8_t* kill_stats, PacketUnitStateVec* equip_pkt, PacketUnitStateVec* inv_pkt, uint8_t* section_40a, uint32_t size_40a) {
    FileSectionBasicInfo* merged_basic_info = nullptr;
    FileSectionStats* merged_stats = nullptr;
    uint8_t* merged_kill_stats = nullptr;
    PacketUnitStateVec* merged_equip = nullptr;
    PacketUnitStateVec* merged_inventory = nullptr;
    uint8_t* merged_param7 = nullptr;
    uint32_t merged_param8 = 0;

    DiskFile file;
    if (file.Open(filename, BinaryFile::kRead, nullptr)) {
        if (file.GetLength() != 0) {
            if (ParsePlayerFile(&file, &merged_basic_info, &merged_stats, &merged_kill_stats, &merged_equip, &merged_inventory, &merged_param7, &merged_param8) == 0) {
                file.Close();
                return 0;
            }
        }

        file.Close();
    }

    if (!file.Open(filename, BinaryFile::kCreate | BinaryFile::kWrite, nullptr)) {
        return 0;
    }

    if (basic_info != nullptr) {
        merged_basic_info = basic_info;
    }
    if (merged_basic_info == nullptr) {
        return 0;
    }

    if (stats != nullptr) {
        merged_stats = stats;
    }
    if (kill_stats != nullptr) {
        merged_kill_stats = kill_stats;
    }
    if (equip_pkt != nullptr) {
        merged_equip = equip_pkt;
    }
    if (inv_pkt != nullptr) {
        merged_inventory = inv_pkt;
    }
    if (section_40a != nullptr) {
        merged_param7 = section_40a;
        merged_param8 = size_40a;
    }

    file.Write(&kPlayerFileMagic, sizeof(kPlayerFileMagic));

    WriteEncryptedSection(file, player_file::SEC_BASIC_INFO, reinterpret_cast<uint8_t*>(merged_basic_info), sizeof(FileSectionBasicInfo));

    if (merged_kill_stats != nullptr) {
        WriteKillStatsSection(file, merged_kill_stats);
    }

    if (merged_param7 != nullptr) {
        WriteEncryptedSection(file, player_file::SEC_UNKNOWN_40A, merged_param7, merged_param8);
    }

    if (merged_equip != nullptr) {
        WriteEncryptedSection(file, player_file::SEC_EQUIPMENT, GetPacketPayload(merged_equip), GetPacketPayloadSize(merged_equip));
    }

    if (merged_stats != nullptr) {
        WriteStatsSection(file, merged_stats);
    }

    if (merged_inventory != nullptr) {
        WriteEncryptedSection(file, player_file::SEC_INVENTORY, GetPacketPayload(merged_inventory), GetPacketPayloadSize(merged_inventory));
    }

#ifndef A2CLIENT
    // part_of_save hook (4F62B1): log character save completion under SVL_SAVES.
    if (g_Director->config.LogMode & SVL_SAVES) {
        log_format("Saved successfully!\n");
    }
#endif
    file.Close();
    return 1;
}

// 4f62e6 (client: 4f7585)
int32_t __cdecl ParsePlayerFile(BinaryFile* file, FileSectionBasicInfo** basic_info, FileSectionStats** stats, uint8_t** kill_stats, PacketUnitStateVec** equipment, PacketUnitStateVec** inventory, uint8_t** section_40a, uint32_t* size_40a) {
#if defined(A2CLIENT) && defined(A2TANGAR_HAT)
    // Tangar: parsing a player file means an existing character is being loaded
    // (gui_bugfix.cpp load_character hook, 4F75F5).
    tangar_stats::creating_new_character = false;
#endif
    *basic_info = nullptr;
    *stats = nullptr;
    *kill_stats = nullptr;
    *equipment = nullptr;
    *inventory = nullptr;
    *section_40a = nullptr;
    *size_40a = 0;

    uint32_t magic = 0;
    file->Read(&magic, sizeof(magic));
    if (magic != kPlayerFileMagic) {
        return 0;
    }

    while (file->GetPosition() < file->GetLength()) {
        PlayerFileSectionHeader header = {};
        file->Read(&header, sizeof(header));

        Director::PlayerFileScratch& pf = g_Director->player_file;
        switch (header.tag) {
            case player_file::SEC_BASIC_INFO: {
                if (!ReadDecryptAndVerify(*file, header, reinterpret_cast<uint8_t*>(&pf.basic_info_buf), sizeof(pf.basic_info_buf))) {
                    return 0;
                }
                *basic_info = &pf.basic_info_buf;
                break;
            }
            case player_file::SEC_STATS: {
                if (!ReadStatsSection(*file, header)) {
                    return 0;
                }
#ifdef A2TANGAR_HAT
                // imp_FixExperience hook (4F6888): clamp loaded sphere XP and money.
                for (int i = 0; i < 5; i++) {
                    if (pf.stats_buf.experience[i] > g_Director->config.max_exp_on_skill) {
                        pf.stats_buf.experience[i] = g_Director->config.max_exp_on_skill;
                    }
                }
                if (pf.stats_buf.money > 0x7FFFFFFFu) {
                    pf.stats_buf.money = 0x7FFFFFFFu;
                }
#endif
                *stats = &pf.stats_buf;
                break;
            }
            case player_file::SEC_KILL_STATS: {
                if (!ReadCompressedKillStats(*file, header)) {
                    return 0;
                }
                *kill_stats = pf.kill_stats_buf;
                break;
            }
            case player_file::SEC_INVENTORY: {
                constexpr size_t kPacketPayloadSize = sizeof(PacketUnitStateVec) - offsetof(PacketUnitStateVec, building_id);
                if (!ReadDecryptAndVerify(*file, header, GetPacketPayload(&pf.inv_packet), kPacketPayloadSize)) {
                    return 0;
                }
                *inventory = &pf.inv_packet;
                break;
            }
            case player_file::SEC_UNKNOWN_40A: {
                if (!ReadDecryptAndVerify(*file, header, pf.section_40a_buf, sizeof(pf.section_40a_buf))) {
                    return 0;
                }
                pf.section_40a_size = header.size;
                *section_40a = pf.section_40a_buf;
                *size_40a = pf.section_40a_size;
                break;
            }
            case player_file::SEC_EQUIPMENT: {
                constexpr size_t kPacketPayloadSize = sizeof(PacketUnitStateVec) - offsetof(PacketUnitStateVec, building_id);
                if (!ReadDecryptAndVerify(*file, header, GetPacketPayload(&pf.equip_packet), kPacketPayloadSize)) {
                    return 0;
                }
                *equipment = &pf.equip_packet;
                break;
            }
            default:
                return 0;
        }
    }

    return 1;
}



#ifdef A2CLIENT
// 49265a (client: 496eb6)
void CGameSession::RefreshCharacterRosterFiles(int val) {
    MainWindow* mwnd = GetMainWindow();

#ifdef A2CLIENT
    if (mwnd->hat_settings.ishat == 0 || mwnd->net_session.internet_game == 0) {
        val = 0;
    }
#endif

    this->characterRosterFilePaths.clear();
    this->characterRosterNames.clear();
    this->characterRosterHatId.clear();

    if (mwnd->sessionMode != SESSION_LOCAL_BATTLE) {
        std::vector<std::filesystem::file_time_type> ftimes;
        for (const DirEntry& entry : FindMatchingFiles("*.a2c")) {
            DiskFile f;
            if (!f.Open(entry.filename.c_str(), BinaryFile::kRead)) {
                continue;
            }

            uint32_t tag = 0;
            f.Read(&tag, 4);
            if (tag == kPlayerFileMagic) {
                PlayerFileSectionHeader hdr = {};
                f.Read(&hdr, 0x10);
                if (hdr.size < sizeof(FileSectionBasicInfo) || hdr.size > 0x10000) {
                    f.Close();
                    continue;
                }

                std::vector<uint8_t> data;
                data.resize(hdr.size);

                f.Read(data.data(), hdr.size);
                DecryptEncryptedData(data.data(), hdr.size, hdr.key);
                if (CalcChecksum(data.data(), hdr.size) == hdr.checksum) {
                    FileSectionBasicInfo* sec = (FileSectionBasicInfo*)data.data();
                    strncpy(this->character_name, sec->nick, sizeof(this->character_name) - 1);
                    this->character_name[sizeof(this->character_name) - 1] = '\0';
                    if (sec->hat_id == 0x529c0291 || sec->hat_id == 0xbaadf00d) {
                        sec->hat_id = mwnd->net_session.hat_id;
                    }
                    if (sec->hat_id == mwnd->net_session.hat_id
                        ) {
                        int idx = 0;
                        for (; idx < static_cast<int>(ftimes.size()); idx++) {
                            if (entry.last_write_time > ftimes[idx]) {
                                break;
                            }
                        }

                        HatCharId hatid;
                        hatid.id1 = sec->id1;
                        hatid.id2 = sec->id2;
#ifndef A2CLIENT
                        ftimes.insert(ftimes.begin() + idx, entry.last_write_time);
                        VecInsertAt(this->characterRosterFilePaths, idx, entry.filename);
                        VecInsertAt(this->characterRosterNames, idx, this->character_name);

                        if (val == 0) {
                            VecInsertAt(this->characterRosterHatId, idx, hatid);
                        } else {
                            for (int i = 0; i < IntSize(this->hat_char_ids); i++) {
                                if (this->hat_char_ids[i].id == hatid.id) {
                                    VecInsertAt(this->characterRosterHatId, idx, hatid);
                                    break;
                                }
                            }
                        }
#else

                        if (val == 0) {
                            ftimes.insert(ftimes.begin() + idx, entry.last_write_time);
                            VecInsertAt(this->characterRosterHatId, idx, hatid);
                            VecInsertAt(this->characterRosterFilePaths, idx, entry.filename);
                            VecInsertAt(this->characterRosterNames, idx, this->character_name);
                        }
                        else {
                            for (int i = 0; i < IntSize(this->hat_char_ids); i++) {
                                if (this->hat_char_ids[i].id == hatid.id) {
                                    ftimes.insert(ftimes.begin() + idx, entry.last_write_time);
                                    VecInsertAt(this->characterRosterHatId, idx, hatid);
                                    VecInsertAt(this->characterRosterFilePaths, idx, entry.filename);
                                    VecInsertAt(this->characterRosterNames, idx, this->character_name);
                                    break;
                                }
                            }
                        }
#endif
                    }
                }
            }
            f.Close();
        }

        this->selectedCharacterRosterFileIndex = 0;
        this->LoadCharacterRosterEntry(this->selectedCharacterRosterFileIndex);
    }

    this->characterRosterNames.push_back(txt_main.GetLine(120)); // New character
}
#endif // A2CLIENT
