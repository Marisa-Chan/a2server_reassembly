// Tangar reborn readiness, ported from srvmgr reborn_readiness.cpp. Field
// mapping onto our types: base stats = unit stat minus equipment_extra, skills =
// hit_values minus equipment_extra.hit_values, per-server kill counters live in
// Player::kill_stats, the character name (with the |clan suffix) is Player::name.

#include "reborn.h"
#include "../director.h"

#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "circle.h"
#include "player_info.h"
#include "thresholds.h"

#include "../core/treasures.h"
#include "../effect.h"
#include "../game_app.h"
#include "../inventory.h"
#include "../item.h"
#include "../net.h"
#include "../player.h"
#include "../table.h"
#include "../unit.h"

namespace reborn {

namespace {

int SkillLevelForExperience(uint32_t experience) {
    return (int)(floor(log10(experience / 1000.0 + 1.0) / log10(1.1)));
}

std::string WithSpaces(int value) {
    std::string s = std::to_string(value);
    int position = (int)s.length() - 3;
    while (position > 0) {
        s.insert(position, " ");
        position -= 3;
    }
    return s;
}

std::string FormatStr(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    return std::string(buf);
}

bool IsWarrior(const Unit* unit) {
    return (unit->unit_attrs & Unit::ATTR_MAGE) == 0;
}

bool IsFemale(const Unit* unit) {
    return unit->typeId == unit_type::hero_fighter_female || unit->typeId == unit_type::hero_mage_female;
}

struct RebornPlayerInfo {
    bool warrior;
    bool female;
    bool solo;
    bool legend;
    int circle;
    uint8_t completed_circles;
    uint8_t ascended;
    uint64_t collected_treasures;
    std::string clan;
    uint32_t has_treasures;
    uint32_t money;
    uint16_t body;
    uint16_t reaction;
    uint16_t mind;
    uint16_t spirit;
    uint32_t experience;
    const uint8_t* monster_kills_by_server_id;
    uint32_t deaths;
    int skills[5];
    int32_t main_sphere;
    int32_t experience_per_sphere[5];
    Unit* unit;
};

void Send(const Player* p, const std::string& message) {
    g_Director->net_main.AnnouncePlayerName(message, (Player*)p);
}

// server id -> monster name, from the game data monster table
// (srvmgr inn.cpp InitializeMobNames, trimmed to what reborn needs).
const std::unordered_map<int, std::string>& MobNamesByServerId() {
    static std::unordered_map<int, std::string> names;
    static std::once_flag once;
    std::call_once(once, []() {
        std::vector<MonsterInfo>& monsters = GetGameDataRes().monsters;
        for (MonsterInfo& m : monsters) {
            TableValuesView<MonsterInfoData> values = m.Values();
            if (values.empty()) {
                continue;
            }
            names[values[0].server_id] = m.name;
        }

        // Human mobs don't have MonsterInfoData attached to them. Hardcode these
        // two for #reborn.
        names[2130] = "2H_Knight4";
        names[2132] = "2F_KnightLeader4";
    });
    return names;
}

void CheckRebornReadiness(ServerIDType server_id, const RebornPlayerInfo& player_info, const Player* p, bool hell);

void RebornReadinessInfoImpl(ServerIDType server_id, const Player* player, bool hell) {
    Human* unit = player->main_unit;

    if (unit == nullptr) {
        return Send(player, "no current unit");
    }

    int32_t has_treasures = 0;
    uint64_t held_unique_treasures = 0;
    if (unit->inventory != nullptr) {
        auto pos = unit->inventory->items.begin();
        while (pos != unit->inventory->items.end()) {
            Item* item = *pos++;
            if (item != nullptr && item->item_id == ItemId::QUEST_TREASURE) {
                has_treasures += item->count;
                for (Effect* eff : item->_effects) {
                    if (eff != nullptr && eff->effect_id == treasures::kTreasureModifierId) {
                        held_unique_treasures |= treasures::BitForId(static_cast<uint8_t>(eff->spell_or_damage & 0xff));
                    }
                }
            }
        }
    }

    std::string full_name = player->name;
    std::string clan;
    size_t separator = full_name.find('|');
    if (separator != std::string::npos) {
        clan = full_name.substr(separator + 1);
    }

    const char* char_name = full_name.c_str();

    ::PlayerInfo* pi = PI_Get(const_cast<Player*>(player));

    RebornPlayerInfo player_info;
    player_info.warrior = IsWarrior(unit);
    player_info.female = IsFemale(unit);
    player_info.solo = char_name[0] == '@' || char_name[0] == '!' || char_name[0] == '_';
    player_info.legend = char_name[0] == '_';
    player_info.circle = circle::PenaltyCircle(unit);
    player_info.completed_circles = (pi != nullptr) ? pi->CompletedCircles : 0;
    player_info.ascended = (pi != nullptr) ? pi->Ascended : 0;
    player_info.collected_treasures = ((pi != nullptr) ? pi->CollectedTreasures : 0ULL) | held_unique_treasures;
    player_info.clan = clan;
    player_info.has_treasures = has_treasures;
    player_info.money = (uint32_t)player->money;
    player_info.body = unit->body - unit->equipment_extra.body;
    player_info.reaction = unit->reaction - unit->equipment_extra.reaction;
    player_info.mind = unit->mind - unit->equipment_extra.mind;
    player_info.spirit = unit->spirit - unit->equipment_extra.spirit;
    player_info.experience = unit->experience; // A2Unit::exp = Humanoid::experience (after hit_values2)
    player_info.monster_kills_by_server_id = player->kill_stats;
    player_info.deaths = player->deaths;
    player_info.unit = unit;

    for (int i = 0; i < 5; ++i) {
        player_info.skills[i] = unit->hit_values.skill_levels[i + 1]
            - unit->equipment_extra.hit_values.skill_levels[i + 1];
        player_info.main_sphere = (int32_t)unit->main_sphere;
        player_info.experience_per_sphere[i] = unit->experience_per_sphere[i];
    }

    thresholds::MaybeReload(thresholds::ResolveThresholdsFile());

    CheckRebornReadiness(server_id, player_info, player, hell);
}

int32_t ServerRequirementsExperience(const RebornPlayerInfo& player_info) {
    return thresholds::Value("reborn.experience", player_info.unit);
}

int32_t ServerRequirementsMoney(const RebornPlayerInfo& player_info) {
    return thresholds::Value("reborn.money", player_info.unit);
}

bool CheckMonsterKills(const RebornPlayerInfo& info, const std::unordered_map<uint16_t, int>* need_kills, std::vector<std::string>& info_lines) {
    if (!need_kills) {
        return true;
    }

    std::string message;

    for (auto it = need_kills->begin(); it != need_kills->end(); ++it) {
        uint8_t got = (it->first < 2560) ? info.monster_kills_by_server_id[it->first] : 0;
        if (got < it->second) {
            if (!message.empty()) {
                message += ",  ";
            }
            const auto& mob_names = MobNamesByServerId();
            auto name_it = mob_names.find(it->first);
            const char* mob_name = (name_it != mob_names.end()) ? name_it->second.c_str() : "";
            message += FormatStr("%s: %d", mob_name, it->second - got);
        }
    }

    if (message.empty()) {
        info_lines.emplace_back("+ You have all the mob kills");
        return true;
    }

    info_lines.emplace_back("- Need kills: " + message);
    return false;
}

bool CheckMoney(const RebornPlayerInfo& info, uint32_t need_money, std::vector<std::string>& info_lines) {
    bool result = true;
    if (info.money < need_money) {
        info_lines.emplace_back(FormatStr("- Need %s money, you have %s", WithSpaces(need_money).c_str(), WithSpaces(info.money).c_str()));
        result = false;
    } else {
        info_lines.emplace_back(FormatStr("+ You have enough money: need %s, you have %s", WithSpaces(need_money).c_str(), WithSpaces(info.money).c_str()));
    }

    return result;
}

bool CheckExperience(const RebornPlayerInfo& info, uint32_t need_experience, std::vector<std::string>& info_lines) {
    bool result = true;
    if (info.experience < need_experience) {
        info_lines.emplace_back(FormatStr("- Need %s experience, you have %s", WithSpaces(need_experience).c_str(), WithSpaces(info.experience).c_str()));
        result = false;
    } else {
        info_lines.emplace_back(FormatStr("+ You have enough experience: need %s, you have %s", WithSpaces(need_experience).c_str(), WithSpaces(info.experience).c_str()));
    }

    if (info.warrior) {
        info_lines.emplace_back(FormatStr("Your skills: %d blade, %d axe, %d bludgeon, %d pike, %d shooting", info.skills[0], info.skills[1], info.skills[2], info.skills[3], info.skills[4]));
    } else {
        info_lines.emplace_back(FormatStr("Your skills: %d fire, %d water, %d air, %d earth, %d astral", info.skills[0], info.skills[1], info.skills[2], info.skills[3], info.skills[4]));
    }

    return result;
}

void SkillsAndCeilings(const RebornPlayerInfo& info, std::vector<std::string>& messages) {
    if (info.warrior) {
        messages.emplace_back(FormatStr("Your skills: %d blade, %d axe, %d bludgeon, %d pike, %d shooting", info.skills[0], info.skills[1], info.skills[2], info.skills[3], info.skills[4]));
    } else {
        messages.emplace_back(FormatStr("Your skills: %d fire, %d water, %d air, %d earth, %d astral", info.skills[0], info.skills[1], info.skills[2], info.skills[3], info.skills[4]));
    }

    const uint32_t limit_main = thresholds::Value("experience_limit.main_skill", info.unit);
    const uint32_t limit_secondary = thresholds::Value("experience_limit.secondary", info.unit);
    if (limit_main != 0 && limit_secondary != 0) {
        int max_skill_main = SkillLevelForExperience(limit_main);
        int max_skill_secondary = SkillLevelForExperience(limit_secondary);

        messages.emplace_back(FormatStr("Max skills at this server: %d primary and astral/shooting, %d secondary", max_skill_main, max_skill_secondary));
    }

    const uint32_t experience_cutoff = thresholds::Value("reborn.experience_cutoff", info.unit);
    if (experience_cutoff == 0) {
        return;
    }

    // If the player were to reborn right now, how much experience per sphere
    // will they have?
    int32_t new_exp[5];

    if (info.circle == 0) {
        for (int i = 0; i < 4; ++i) {
            new_exp[i] = info.experience_per_sphere[i] / 2;
        }

        if (info.main_sphere >= 1 && info.main_sphere <= 5) {
            new_exp[info.main_sphere - 1] = 0;
        }

        if (info.deaths == 0) {
            new_exp[4] = info.experience_per_sphere[4] / 2;
        } else if (info.warrior) {
            new_exp[4] = info.experience_per_sphere[4] / (int)(g_Director->config.ServerID + 1);
        } else {
            new_exp[4] = 0;
        }
    } else {
        for (int i = 0; i < 5; ++i) {
            new_exp[i] = 0;
        }
    }

    int skills[5];
    for (int i = 0; i < 5; ++i) {
        if (new_exp[i] > (int32_t)experience_cutoff) {
            new_exp[i] = experience_cutoff;
        }

        skills[i] = SkillLevelForExperience((uint32_t)new_exp[i]);
    }

    if (info.warrior) {
        messages.emplace_back(FormatStr("Upon reborn, your skills will be: %d blade, %d axe, %d bludgeon, %d pike, %d shooting", skills[0], skills[1], skills[2], skills[3], skills[4]));
    } else {
        messages.emplace_back(FormatStr("Upon reborn, your skills will be: %d fire, %d water, %d air, %d earth, %d astral", skills[0], skills[1], skills[2], skills[3], skills[4]));
    }
}

bool CheckUniqueTreasures(const RebornPlayerInfo& info, std::vector<std::string>& info_lines) {
    const int32_t have = treasures::Popcount(info.collected_treasures & treasures::kAllTreasuresMask);
    if (treasures::HasAllTreasures(info.collected_treasures)) {
        info_lines.emplace_back(FormatStr("+ You have all %d unique endgame treasures", treasures::kTotalUniqueTreasures));
        return true;
    }

    info_lines.emplace_back(FormatStr("- Unique endgame treasures: %d / %d", have, treasures::kTotalUniqueTreasures));
    std::vector<std::string> missing = treasures::MissingTreasureNames(info.collected_treasures);
    std::string line;
    for (size_t i = 0; i < missing.size(); ++i) {
        if (!line.empty() && line.size() + missing[i].size() + 2 > 180) {
            info_lines.emplace_back("  Missing: " + line);
            line.clear();
        }
        if (!line.empty()) {
            line += ", ";
        }
        line += missing[i];
    }
    if (!line.empty()) {
        info_lines.emplace_back("  Missing: " + line);
    }
    return false;
}

void CheckAscendReadiness(const RebornPlayerInfo& info, const Player* p) {
    if (info.ascended > 0) {
        Send(p, "You have already ascended! Use #hell to check circle requirements.");
        return;
    }

    std::vector<std::string> info_lines;
    const uint32_t need_money = thresholds::Value("ascend.money", info.unit);
    bool ready = CheckUniqueTreasures(info, info_lines);
    if (need_money > 0) {
        ready &= CheckMoney(info, need_money, info_lines);
    }
    const int32_t max_body = info.female ? 56 : 55;
    info_lines.emplace_back(FormatStr("Your stats: %d body, %d reaction, %d mind, %d spirit (max: %d-76-76-76)",
                                      info.body, info.reaction, info.mind, info.spirit, max_body));

    if (ready) {
        if (info.clan == "ascend") {
            Send(p, "Ready to ascend! Make camp to ascend (resets to 1/1/1/1, shelves gear & relic).");
        } else {
            Send(p, "Ready to ascend! Rename to 'ascend' and make camp (resets to 1/1/1/1, shelves gear & relic).");
        }
    } else {
        Send(p, "*NOT* ready to ascend. Requirements:");
    }
    for (auto it = info_lines.cbegin(); it != info_lines.cend(); ++it) {
        Send(p, *it);
    }
}

const std::vector<std::string> no_more_circles_snark{
    "Congratulations! You've officially run out of hell. Please see yourself out through the gift shop.",
    "You've reached the end of hell. There is literally nothing past this. Good job!",
    "Well done. You've completed your tour of eternal damnation. No refunds.",
    "You really thought there was more? This isn't a buffet, it's hell. Portions are controlled.",
    "Beyond this point is only your own imagination. Frankly, that's probably worse.",
    "Beyond this point lies the void... and your own foolish ambition. Turn back, overachiever.",
    "You have reached Level: Overachiever. Quest: Stop trying to break the Universe. Status: Failed.",
    "How did you beat all of hell? Are you a doomguy or something?",
};

void CheckCircleReadiness(const RebornPlayerInfo& info, const Player* p) {
    constexpr uint8_t kAllCirclesMask = 0x7F;
    if ((info.completed_circles & kAllCirclesMask) == kAllCirclesMask) {
        int snark = std::rand() % no_more_circles_snark.size();
        Send(p, no_more_circles_snark[snark]);
        return;
    }

    const bool current_unclaimed = (info.circle >= 1 && info.circle <= 7 &&
                                    (info.completed_circles & (1u << (info.circle - 1))) == 0);

    bool ready = true;
    std::vector<std::string> info_lines;
    const uint32_t need_money = current_unclaimed ? thresholds::Value("hell.money", info.unit) : 0;
    const uint32_t need_experience = thresholds::Value("hell.experience", info.unit);
    const uint32_t need_reaction = thresholds::Value("hell.stats.reaction", info.unit);
    const uint32_t need_mind = thresholds::Value("hell.stats.mind", info.unit);
    const uint32_t need_spirit = thresholds::Value("hell.stats.spirit", info.unit);

    ready &= CheckUniqueTreasures(info, info_lines);

    if (info.reaction < need_reaction || info.mind < need_mind || info.spirit < need_spirit) {
        ready = false;
        info_lines.emplace_back(FormatStr("- Need stats: you have %d body, %d reaction, %d mind, %d spirit (need 76 in reaction, mind and spirit)",
                                          info.body, info.reaction, info.mind, info.spirit));
    } else {
        info_lines.emplace_back("+ You have maxed out stats");
    }

    auto hell_needs_kills = thresholds::Mobs("hell.mobs", info.unit);

    if (need_money > 0) {
        ready &= CheckMoney(info, need_money, info_lines);
    }
    ready &= CheckExperience(info, need_experience, info_lines);
    ready &= CheckMonsterKills(info, hell_needs_kills ? &(*hell_needs_kills) : nullptr, info_lines);

    uint8_t after_mask = info.completed_circles;
    if (current_unclaimed) {
        after_mask |= static_cast<uint8_t>(1u << (info.circle - 1));
    }
    std::string remaining;
    for (int i = 1; i <= 7; ++i) {
        if ((after_mask & (1u << (i - 1))) == 0) {
            if (!remaining.empty()) {
                remaining += ", ";
            }
            remaining += std::to_string(i);
        }
    }
    if (!remaining.empty()) {
        info_lines.emplace_back("Remaining uncompleted circles: " + remaining);
    }

    if (ready) {
        if (current_unclaimed) {
            if (remaining.empty()) {
                Send(p, "Ready to claim your final circle relic! Rename to 'hell' and make camp (resets to 1/1/1/1, shelves gear & relic on NIGHTMARE).");
            } else {
                Send(p, "Ready for hell! Rename to 'hell' (lowest uncompleted) or 'hell<N>' and make camp (claims this circle's relic & resets to 1/1/1/1).");
            }
        } else {
            Send(p, "Ready for hell! Rename to 'hell' (lowest uncompleted) or 'hell<N>' and make camp.");
        }
    } else {
        Send(p, "*NOT* ready for hell. Requirements:");
    }
    for (auto it = info_lines.cbegin(); it != info_lines.cend(); ++it) {
        Send(p, *it);
    }
}

void CheckRebornReadiness(ServerIDType server_id, const RebornPlayerInfo& player_info, const Player* p, bool hell) {
    if (server_id >= NIGHTMARE) {
        if (player_info.circle != 0 || hell) {
            return CheckCircleReadiness(player_info, p);
        }

        return CheckAscendReadiness(player_info, p);
    }

    uint32_t need_reaction = thresholds::Value("reborn.stats.reaction", player_info.unit);
    uint32_t need_mind = thresholds::Value("reborn.stats.mind", player_info.unit);
    uint32_t need_spirit = thresholds::Value("reborn.stats.spirit", player_info.unit);

    uint32_t treasure_gives_gold = thresholds::Value("treasure_award", player_info.unit);

    uint32_t need_experience = ServerRequirementsExperience(player_info);
    uint32_t need_money = ServerRequirementsMoney(player_info);
    need_money -= treasure_gives_gold;

    bool ready_for_reborn = true;
    std::vector<std::string> info_lines;

    if (server_id == HARD) {
        if (player_info.reaction < need_reaction || player_info.mind < need_mind || player_info.spirit < need_spirit) {
            ready_for_reborn = false;
            info_lines.emplace_back(FormatStr("- Need %d reaction, %d mind and %d spirit, you have: %d reaction, %d mind, %d spirit (also you have %d body)", need_reaction, need_mind, need_spirit, player_info.reaction, player_info.mind, player_info.spirit, player_info.body));
        } else {
            info_lines.emplace_back(FormatStr("+ You have %d reaction, %d mind and %d spirit (also you have %d body)", player_info.reaction, player_info.mind, player_info.spirit, player_info.body));
        }
    } else {
        if (need_mind) {
            if (player_info.mind < need_mind) {
                ready_for_reborn = false;
                info_lines.emplace_back(FormatStr("- Need %d mind, you have %d (also you have: %d body, %d reaction, %d spirit)", need_mind, player_info.mind, player_info.body, player_info.reaction, player_info.spirit));
            } else if (need_mind > 0) {
                info_lines.emplace_back(FormatStr("+ You have %d mind (also you have: %d body, %d reaction, %d spirit)", player_info.mind, player_info.body, player_info.reaction, player_info.spirit));
            }
        }

        if (need_reaction) {
            if (player_info.reaction < need_reaction) {
                ready_for_reborn = false;
                info_lines.emplace_back(FormatStr("- Need %d reaction, you have %d (also you have: %d body, %d mind, %d spirit)", need_reaction, player_info.reaction, player_info.body, player_info.mind, player_info.spirit));
            } else if (need_reaction > 0) {
                info_lines.emplace_back(FormatStr("+ You have %d reaction (also you have: %d body, %d mind, %d spirit)", player_info.reaction, player_info.body, player_info.mind, player_info.spirit));
            }
        }
    }

    uint32_t need_treasures = thresholds::Value("reborn.treasures", player_info.unit);

    if (need_treasures > 1) {
        if (player_info.has_treasures < need_treasures) {
            ready_for_reborn = false;
            info_lines.emplace_back(FormatStr("- Need %d treasures from a boss or a minion, you have %d", need_treasures, player_info.has_treasures));
        } else {
            info_lines.emplace_back(FormatStr("+ You have %d treasures", player_info.has_treasures));
        }
    } else {
        if (!player_info.has_treasures) {
            ready_for_reborn = false;
            info_lines.emplace_back("- Need the treasure from a boss or a minion");
        } else {
            info_lines.emplace_back("+ You have the treasure");
        }
    }

    if (player_info.money < need_money) {
        ready_for_reborn = false;
        info_lines.emplace_back(FormatStr("- Need %s money, you have %s", WithSpaces(need_money).c_str(), WithSpaces(player_info.money).c_str()));
    } else if (need_money > 0) {
        info_lines.emplace_back(FormatStr("+ You have enough money: need %s, you have %s", WithSpaces(need_money).c_str(), WithSpaces(player_info.money).c_str()));
    }

    if (player_info.experience < need_experience) {
        ready_for_reborn = false;
        info_lines.emplace_back(FormatStr("- Need %s experience, you have %s", WithSpaces(need_experience).c_str(), WithSpaces(player_info.experience).c_str()));
    } else if (need_experience > 0) {
        info_lines.emplace_back(FormatStr("+ You have enough experience: need %s, you have %s", WithSpaces(need_experience).c_str(), WithSpaces(player_info.experience).c_str()));
    }

    auto needs_kills = thresholds::Mobs("reborn.mobs", player_info.unit);
    ready_for_reborn &= CheckMonsterKills(player_info, needs_kills ? &(*needs_kills) : nullptr, info_lines);

    SkillsAndCeilings(player_info, info_lines);

    const char* category;
    if (player_info.circle) {
        category = "hell";
    } else if (player_info.deaths <= 1) {
        category = "hardcore";
    } else {
        category = "regular";
    }

    if (ready_for_reborn) {
        Send(p, FormatStr("Ready for reborn! Requirements for %s character at server %d:", category, (int)server_id));
    } else {
        Send(p, FormatStr("*NOT* ready for reborn. Requirements for %s character at server %d:", category, (int)server_id));
    }
    for (std::vector<std::string>::const_iterator it = info_lines.cbegin(); it != info_lines.cend(); ++it) {
        Send(p, *it);
    }
}

} // namespace

// Called from Server::CheatCommand (#reborn / #hell).
void RebornReadinessInfo(ServerIDType server_id, const Player* player, bool hell) {
    RebornReadinessInfoImpl(server_id, player, hell);
}

} // namespace reborn
