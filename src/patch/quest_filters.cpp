// Ported from srvmgr/quests.cpp (filters + quest lookups) and inn.cpp
// (InitializeMobNames + NormalizeMobName).

#include "quest_filters.h"
#include "../director.h"

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <unordered_map>

#include "config_new.h"
#include "player_settings.h"

#include "../game_app.h"
#include "../player.h"
#include "../quest.h"
#include "../quest_map.h"
#include "../table.h"
#include "../unit.h"

namespace tangar_quests {

namespace {

std::string NormalizeMobName(const char* name) {
    std::string result = name;

    for (auto it = result.begin(); it != result.end(); ++it) {
        if (*it == '-') {
            *it = '_';
        } else {
            *it = tolower(*it);
        }
    }

    return result;
}

std::unordered_map<int, std::string> mob_names;                     // (face<<8|typeId) -> normalized name
std::unordered_map<int, std::string> mob_names_raw;                 // (face<<8|typeId) -> raw display name
std::unordered_map<int, std::string> mob_names_by_server_id_normed; // server_id -> normalized name
std::vector<std::string> all_mob_names_normed;                      // sorted, unique values of mob_names_by_server_id_normed

std::once_flag mob_names_once;

void InitializeMobNames() {
    std::call_once(mob_names_once, []() {
        std::unordered_map<int, std::string> mob_names_by_server_id;

        const std::vector<MonsterInfo>& monsters = GetGameDataRes().monsters;
        for (int i = 0; i < static_cast<int>(monsters.size()); i++) {
            const MonsterInfo& m = monsters[i];
            if (m.Values().empty()) {
                continue;
            }
            const MonsterInfoData& d = m.Values()[0];

            // Add necros share the same type_id=99. Same with druids (100) and
            // catapults (101).
            std::string name = m.name;
            if (d.type_id == unit_type::necromancer) {
                name = "Necro";
            } else if (d.type_id == unit_type::druid) {
                name = "Druid";
            } else if (d.type_id == unit_type::catapult) {
                name = "Catapult";
            }

            const int mob_type = MonsterTypeFace::Make(d.type_id, d.face);
            mob_names[mob_type] = NormalizeMobName(name.c_str());
            mob_names_raw[mob_type] = name;
            mob_names_by_server_id[d.server_id] = m.name.c_str();
        }

        // Human mobs don't have MonsterInfoData attached to them. Hardcode these
        // two for #reborn.
        mob_names_by_server_id[2130] = "2H_Knight4";
        mob_names_by_server_id[2132] = "2F_KnightLeader4";

        for (auto it = mob_names_by_server_id.begin(); it != mob_names_by_server_id.end(); ++it) {
            mob_names_by_server_id_normed[it->first] = NormalizeMobName(it->second.c_str());
        }

        // Most mobs of the first level don't have a suffix, which makes it
        // impossible to choose only them with filters. For example, the ghost is
        // `Ghost`, but a filter `Ghost` would also match `Ghost.2`. Append `.1`
        // to each mob name that doesn't have a level.
        for (auto it = mob_names_by_server_id_normed.begin(); it != mob_names_by_server_id_normed.end(); ++it) {
            if (!it->second.empty()) {
                const char mob_name_end = it->second.back();
                if (mob_name_end < '0' || mob_name_end > '9') {
                    it->second += ".1";
                }
            }
        }
        for (auto it = mob_names.begin(); it != mob_names.end(); ++it) {
            if (!it->second.empty()) {
                const char mob_name_end = it->second.back();
                if (mob_name_end < '0' || mob_name_end > '9') {
                    it->second += ".1";
                }
            }
        }

        all_mob_names_normed.clear();
        all_mob_names_normed.reserve(mob_names_by_server_id_normed.size());
        for (auto it = mob_names_by_server_id_normed.begin(); it != mob_names_by_server_id_normed.end(); ++it) {
            if (!it->second.empty()) {
                all_mob_names_normed.push_back(it->second);
            }
        }
        std::sort(all_mob_names_normed.begin(), all_mob_names_normed.end());
        all_mob_names_normed.erase(
            std::unique(all_mob_names_normed.begin(), all_mob_names_normed.end()),
            all_mob_names_normed.end());
    });
}

const std::string& LookupMobMap(const std::unordered_map<int, std::string>& map, int key) {
    static const std::string kEmpty;
    auto it = map.find(key);
    return (it != map.end()) ? it->second : kEmpty;
}

// True if the player has a live quest of this Kind with this obj.
bool PlayerHasQuest(int32_t kind, uint32_t player_id, uint32_t obj, bool obj_low16) {
    auto pos = g_Director->quest_map.quests_map.begin();
    Quest* quest = nullptr;
    uint32_t key = 0;
    while (pos != g_Director->quest_map.quests_map.end()) {
        auto _cur_pos = pos++; key = _cur_pos->first; quest = _cur_pos->second;
        if (quest == nullptr || quest->Kind() != kind) {
            continue;
        }
        if (quest->quest_data.player_id != player_id) {
            continue;
        }
        if (obj_low16) {
            if ((int16_t)(quest->quest_data.obj & 0xFFFF) == (int16_t)obj) {
                return true;
            }
        } else if (quest->quest_data.obj == obj) {
            return true;
        }
    }
    return false;
}

} // namespace

bool FilterKillNCandidate(Player* player, int32_t quest_monster_type) {
    // Is this unit type already in the player's quests?
    if (g_Director->config.AllowOnlyOneQuest_KillNMonsters && PlayerHasQuest(Quest::KIND_KILL_N, player->player_id, (uint32_t)quest_monster_type, false)) {
        return false;
    }

    if (g_Director->config.AllowQuestFilters) {
        InitializeMobNames();

        settings::PlayerSettings* player_settings = settings::Find(player->name.c_str());
        if (player_settings != nullptr) {
            const std::string& name_filter = player_settings->quest_filter;
            if (LookupMobMap(mob_names, quest_monster_type).find(name_filter) == std::string::npos) {
                return false;
            }
        }
    }

    return true;
}

bool FilterKillMobCandidate(Player* player, Unit* candidate) {
    // Is this unit already in the player's quests? A kill-the-monster quest stores
    // the unit's id (Token::building_id, low 16 bits like the DLL's id_ext.id);
    // server_id is the monster type id, used only by the name filter below.
    if (g_Director->config.AllowOnlyOneQuest_KillTheMonster && PlayerHasQuest(Quest::KIND_KILL_MOB, player->player_id, candidate->building_id, true)) {
        return false;
    }

    if (g_Director->config.AllowQuestFilters) {
        InitializeMobNames();

        settings::PlayerSettings* player_settings = settings::Find(player->name.c_str());
        if (player_settings != nullptr) {
            const std::string& name_filter = player_settings->quest_filter;
            if (LookupMobMap(mob_names_by_server_id_normed, candidate->server_id).find(name_filter) == std::string::npos) {
                return false;
            }
        }
    }

    return true;
}

bool FilterKillGroupCandidateUnit(Player* player, Unit* unit) {
    if (g_Director->config.AllowQuestFilters) {
        InitializeMobNames();

        settings::PlayerSettings* player_settings = settings::Find(player->name.c_str());
        if (player_settings != nullptr) {
            const std::string& name_filter = player_settings->quest_filter;
            if (LookupMobMap(mob_names_by_server_id_normed, unit->server_id).find(name_filter) == std::string::npos) {
                return false; // Retry with the next unit in group.
            }
        }
    }
    return true;
}

bool HasQuestForMonsterGroup(Player* player, int32_t group_id) {
    return PlayerHasQuest(Quest::KIND_KILL_GROUP, player->player_id, (uint32_t)group_id, false);
}

int CountMatchingMobs(const std::string& filter) {
    InitializeMobNames();

    int matching_mobs = 0;
    for (auto mob = mob_names_by_server_id_normed.begin(); mob != mob_names_by_server_id_normed.end(); ++mob) {
        if (mob->second.find(filter) != std::string::npos) {
            matching_mobs++;
        }
    }
    return matching_mobs;
}

const std::vector<std::string>& AllNormalizedMobNames() {
    InitializeMobNames();
    return all_mob_names_normed;
}

std::vector<std::string> QuestStateNMonsters(Player* player) {
    std::vector<std::string> result;
    if (player == nullptr) {
        return result;
    }

    InitializeMobNames();

    auto pos = g_Director->quest_map.quests_map.begin();
    Quest* quest = nullptr;
    uint32_t key = 0;
    while (pos != g_Director->quest_map.quests_map.end()) {
        auto _cur_pos = pos++; key = _cur_pos->first; quest = _cur_pos->second;
        if (quest == nullptr || quest->Kind() != Quest::KIND_KILL_N) {
            continue;
        }
        if ((int16_t)(player->player_id & 0xFFFF) == (int16_t)(quest->quest_data.player_id & 0xFFFF)) {
            char buf[256];
            std::snprintf(buf, sizeof(buf), "Quest to kill %s: %d out of %d done",
                          LookupMobMap(mob_names_raw, (int)quest->quest_data.obj).c_str(),
                          (int)quest->progress,
                          (int)quest->quest_data.limit);
            result.push_back(buf);
        }
    }
    return result;
}

// 565B27
uint32_t InnScrollsReward(Player* player, uint32_t reward) {
    if (player != nullptr && player->main_unit != nullptr && (player->main_unit->unit_attrs & Unit::ATTR_MAGE) == 0) {
        // Note: max reward is 16383000, so this doesn't overflow.
        return static_cast<uint32_t>(reward * 1.5);
    }

    // Mages don't get scrolls.
    return 0;
}

// 5660C8
bool SkipPotionReward() {
    return g_Director->config.ServerID >= NIGHTMARE;
}

// 5666C1
bool SkipExperienceReward() {
    return true;
}

} // namespace tangar_quests
