#include "update_character.h"

#include <algorithm>
#include <limits>
#include <unordered_map>

#include "circle.h"
#include "constants.h"
#include "core/treasures.h"
#include "item.h"
#include "kill_stats.h"
#include "relic.h"
#include "shelf.h"
#include "sql.h"
#include "thresholds.h"
#include "utils.h"

namespace update_character {

bool HasKillsForReborn(CCharacter& chr, ServerIDType server_id) {
    auto mobs = thresholds::Mobs("reborn.mobs", chr, server_id);
    if (!mobs) {
        return true;
    }

    KillStats stats;
    if (!stats.Unmarshal(chr.Section55555555)) {
        return true; // Should not happen. Return `true` to simplify tests.
    }

    for (auto it = mobs->begin(); it != mobs->end(); ++it) {
        if (stats.by_server_id[it->first] < it->second) {
            Printf(LOG_Info, "[reborn-kills] Player %s has %d kills of %d, want %d\n",
                   chr.GetFullName().c_str(), stats.by_server_id[it->first], it->first, it->second);
            return false;
        }
    }

    return true;
}

void ClearMonsterKills(CCharacter& chr) {
    KillStats kill_stats;
    kill_stats.by_server_id.fill(0);

    chr.Section55555555.Reset();
    if (!kill_stats.Marshal(chr.Section55555555)) {
        Printf(LOG_Error, "[reborn-kills] failed to marshal zero kill stats\n");
    }
}

void DrinkTreasure(CCharacter& chr, ServerIDType server_id, uint64_t treasure_mask) {
    if (server_id < NIGHTMARE) {
        return;
    }

    uint64_t valid_mask = treasure_mask & treasures::kAllTreasuresMask;
    uint64_t new_bits = valid_mask & ~chr.CollectedTreasures;
    if (new_bits != 0) {
        const int32_t s6_before = treasures::Popcount(chr.CollectedTreasures & treasures::kServer6Mask);
        chr.CollectedTreasures |= new_bits;
        const int32_t s6_after = treasures::Popcount(chr.CollectedTreasures & treasures::kServer6Mask);
        chr.Body = treasures::NextBodyAfterS6(chr.Body, s6_before, s6_after, chr.IsFemale());

        treasures::TargetStats target = treasures::ComputeTargetStats(chr.CollectedTreasures, chr.IsFemale());
        if (target.mind > chr.Mind) {
            chr.Mind = target.mind;
        }
        if (target.spirit > chr.Spirit) {
            chr.Spirit = target.spirit;
        }
        if (target.reaction > chr.Reaction) {
            chr.Reaction = target.reaction;
        }
    }
}

bool TryAscend(CCharacter& chr, ServerIDType server_id, shelf::StoreOnShelfFunction store_on_shelf, bool emboss_relics) {
    if (server_id < NIGHTMARE || chr.Clan != "ascend" || circle::Circle(chr) != 0 || chr.Ascended != 0) {
        return false;
    }
    if (!treasures::HasAllTreasures(chr.CollectedTreasures)) {
        return false;
    }

    uint32_t need_money = thresholds::Value("ascend.money", chr, server_id);
    if (chr.Money < need_money) {
        Printf(LOG_Info, "[ascend] '%s' failed ascend check: money (%u < %u)\n",
               chr.GetFullName().c_str(), chr.Money, need_money);
        return false;
    }

    // Explicit one-time Ascension on Circle 0 with clan `ascend` once all 31 unique treasures are collected
    // and ascend.money (2147m) is paid.
    // Price of ascension: character pays ascend.money and is cut back to 1/1/1/1 (0 exp, cleared kills &
    // collected_treasures), with gear and the new Ascension relic shelved on NIGHTMARE
    // (for Legends/Pures, the relic is auto-returned upon next HARD -> NIGHTMARE reborn).
    CItem reward = chr.IsWizard() ? ascension_staff : ascension_crown;
    if (!IsLegend(chr) && !IsPure(chr)) {
        if (emboss_relics) {
            uint32_t sigil = BestowSigil(chr);
            if (!sigil || !EmbossSigil(reward, sigil)) {
                Printf(LOG_Warning, "[ascend] Failed to bestow/emboss sigil for character '%s'\n", chr.GetFullName().c_str());
                return false;
            }
        }
        chr.Bag.Items.insert(chr.Bag.Items.begin(), reward);
    } else if (emboss_relics) {
        // Ensure sigil row exists for the newly ascended challenge character.
        BestowSigil(chr);
    }

    chr.Money -= need_money;
    chr.Ascended = 1;
    ClearMonsterKills(chr);
    chr.CollectedTreasures = 0;

    StoreOnShelf(server_id, chr, true, store_on_shelf);

    if (chr.Deaths == 0) {
        chr.Money = 133; // HC: leave 133 gold to buy a bow
    }

    chr.Body = chr.Reaction = chr.Mind = chr.Spirit = 1;
    chr.ExpFireBlade = chr.ExpWaterAxe = chr.ExpAirBludgeon = chr.ExpEarthPike = chr.ExpAstralShooting = 0;

    if (chr.IsWizard()) {
        WipeSpells(chr);
    }

    Printf(LOG_Info, "[ascend] Character '%s' ascended (relic id=%u) and reset to 1/1/1/1\n",
           chr.GetFullName().c_str(), reward.Id);
    return true;
}

const char* NightmareCheckpoint(const CCharacter& chr, uint64_t treasures_before) {
    auto newly_completed = [&](uint64_t server_mask) {
        return (chr.CollectedTreasures & server_mask) == server_mask &&
               (treasures_before & server_mask) != server_mask;
    };

    if (newly_completed(treasures::kServer6Mask)) {
        return "nightmare";
    }
    if (newly_completed(treasures::kServer7Mask)) {
        return "quest_1";
    }
    if (newly_completed(treasures::kServer8Mask)) {
        return "quest_2";
    }
    if (newly_completed(treasures::kServer9Mask)) {
        return "quest_3";
    }
    if (newly_completed(treasures::kServer10Mask)) {
        return "quest_4";
    }

    return nullptr;
}

void SaveTreasurePoints(int character_id, ServerIDType server_id, unsigned int points) {
    if (points == 0) {
        return;
    }

    auto read = SimpleSQL{Format("SELECT treasure_points FROM treasure WHERE server_id = %d AND character_id = %d;", server_id, character_id)};
    if (!read) {
        return;
    }

    if (read.result->NumRows() > 0) {
        SimpleSQL{Format("UPDATE treasure SET treasure_points = treasure_points + %d WHERE server_id = %d AND character_id = %d;", points, server_id, character_id)};
    } else {
        SimpleSQL{Format("INSERT INTO treasure (server_id, character_id, treasure_points) VALUES (%d, %d, %d);", server_id, character_id, points)};
    }
}

void VisitShelf(CCharacter& chr, ServerIDType server_id) {
    if (chr.Clan == "d" || chr.Clan == "deposit") { // Deposit items.
        shelf::ItemsToSavingsBook(chr, server_id, chr.Bag.Items);
    } else if (chr.Clan == "w" || chr.Clan == "withdraw") { // Withdraw items.
        shelf::ItemsFromSavingsBook(chr, server_id, chr.Bag.Items);
    } else if (chr.Clan.find("dg") == 0) { // Deposit gold.
        if (chr.Clan == "dg") { // Default: 90% of total gold.
            chr.Money = shelf::MoneyToSavingsBook(chr, server_id, chr.Bag.Items, chr.Money, chr.Money - (chr.Money / 10));
        } else {
            std::string percentage_str = chr.Clan.substr(2);
            if (CheckInt(percentage_str)) { // Deposit given percentage of total gold.
                int percentage = StrToInt(percentage_str);
                if (0 < percentage && percentage <= 100) {
                    double ratio = percentage / 100.0;
                    chr.Money = shelf::MoneyToSavingsBook(chr, server_id, chr.Bag.Items, chr.Money, static_cast<int32_t>(chr.Money * ratio));
                }
            }
        }
    } else if (chr.Clan == "wg") { // Withdraw gold.
        chr.Money = shelf::MoneyFromSavingsBook(chr, server_id, chr.Bag.Items, chr.Money, (std::numeric_limits<int32_t>::max)());
    }
}

void WipeSpells(CCharacter& chr) {
    switch (chr.MainSkill) {
        case 1: chr.Spells = 16777218; break; // fire
        case 2: chr.Spells = 16777248; break; // water
        case 3: chr.Spells = 16778240; break; // air
        case 4: chr.Spells = 16842752; break; // earth
    }
}

void StoreOnShelf(ServerIDType server_id, CCharacter& chr, bool store_dress, shelf::StoreOnShelfFunction store_on_shelf) {
    std::vector<CItem> items = std::move(chr.Bag.Items);
    chr.Bag.Items.clear();

    if (store_dress) {
        items.insert(items.end(), chr.Dress.Items.begin(), chr.Dress.Items.end());

        CItem nothing{.Id=0, .IsMagic=0, .Price=0, .Count=1};
        chr.Dress = CItemList{
            .UnknownValue2=40,
            .Items={nothing, nothing, nothing, nothing, nothing, nothing, nothing, nothing, nothing, nothing, nothing, nothing},
        };
    }

    // Legends and Pures cannot access shelves: keep non-relic gear & gold going
    // to cabinet 0, but strip relics so they cannot leak or duplicate.
    if (IsLegend(chr) || IsPure(chr)) {
        items.erase(
            std::remove_if(items.begin(), items.end(), [](const CItem& item) {
                return IsRelic(item);
            }),
            items.end());
    }

    if (!store_on_shelf(chr, server_id, std::move(items), chr.Money)) {
        Printf(LOG_Warning, "Failed to store items on shelf upon reborn for character %s at server %d\n", chr.GetFullName().c_str(), server_id);
    }

    chr.Money = 0;
}

void ReturnEarnedRelics(CCharacter& chr, bool emboss_relics) {
    std::unordered_map<uint16_t, int> held;
    for (const auto& item : chr.Dress.Items) {
        if (IsRelic(item)) {
            held[item.Id] += 1;
        }
    }
    for (const auto& item : chr.Bag.Items) {
        if (IsRelic(item)) {
            held[item.Id] += 1;
        }
    }

    auto give_missing = [&](CItem item, int expected) {
        if (item.Id == 0 || expected <= 0) {
            return;
        }
        int missing = expected - held[item.Id];
        for (int i = 0; i < missing; ++i) {
            CItem copy = item;
            if (emboss_relics) {
                uint32_t sigil = BestowSigil(chr);
                if (!sigil || !EmbossSigil(copy, sigil)) {
                    Printf(LOG_Warning, "[relic] Failed to emboss returned relic id=%u for '%s'\n",
                           copy.Id, chr.GetFullName().c_str());
                    continue;
                }
            }
            Printf(LOG_Info, "[relic] Returning earned relic id=%u to challenge character '%s'\n",
                   copy.Id, chr.GetFullName().c_str());
            chr.Bag.Items.insert(chr.Bag.Items.begin(), copy);
            held[item.Id] += 1;
        }
    };

    if (chr.Ascended > 0) {
        give_missing(chr.IsWizard() ? ascension_staff : ascension_crown, static_cast<int>(chr.Ascended));
    }

    for (int i = 1; i <= circle::kMaxCircle; ++i) {
        if (circle::IsCompleted(chr, i)) {
            give_missing(circle::Reward(chr.Sex, i), 1);
        }
    }
}

bool IsAttemptingReborn(const CCharacter& chr, ServerIDType server_id) {
    uint32_t mind = thresholds::Value("reborn.stats.mind", chr, server_id);
    if (mind != 0 && chr.Mind < mind) {
        return false;
    }

    uint32_t reaction = thresholds::Value("reborn.stats.reaction", chr, server_id);
    if (reaction != 0 && chr.Reaction < reaction) {
        return false;
    }

    uint32_t spirit = thresholds::Value("reborn.stats.spirit", chr, server_id);
    if (spirit != 0 && chr.Spirit < spirit) {
        return false;
    }

    return mind > 0 || reaction > 0 || spirit > 0;
}

bool MeetsRebornCriteria(CCharacter& chr, ServerIDType server_id, int have_treasures) {
    int need_treasures = static_cast<int>(thresholds::Value("reborn.treasures", chr, server_id));
    if (have_treasures < need_treasures) {
        return false;
    }

    uint32_t price = RebornPrice(chr, server_id);
    if (chr.Money < price) {
        return false;
    }

    uint32_t need_experience = thresholds::Value("reborn.experience", chr, server_id);
    if (chr.TotalExperience() < need_experience) {
        return false;
    }

    return HasKillsForReborn(chr, server_id);
}

void FailReborn(CCharacter& chr, ServerIDType server_id) {
    uint8_t stat_ceiling = static_cast<uint8_t>(thresholds::Value("reborn.failure.stat_ceiling", chr, server_id));
    if (stat_ceiling == 0) {
        return;
    }

    chr.Body = (std::min)(chr.Body, stat_ceiling);
    chr.Reaction = (std::min)(chr.Reaction, stat_ceiling);
    chr.Mind = (std::min)(chr.Mind, stat_ceiling);
    chr.Spirit = (std::min)(chr.Spirit, stat_ceiling);
}

uint32_t RebornPrice(const CCharacter& chr, ServerIDType server_id) {
    return thresholds::Value("reborn.money", chr, server_id);
}

ConsumedTreasures ConsumeTreasures(CCharacter& chr, ServerIDType server_id) {
    const uint16_t treasure_item_id = ItemId::QUEST_TREASURE;
    ConsumedTreasures out;

    for (const auto& item : chr.Bag.Items) {
        if (item.Id == treasure_item_id) {
            out.count += static_cast<int>(item.Count);
            for (const auto& eff : item.Effects) {
                if (eff.Id1 == treasures::kTreasureModifierId) {
                    out.unique_mask |= treasures::BitForId(eff.Value1);
                }
            }
        }
    }

    if (out.count > 0) {
        std::vector<CItem> new_items;
        new_items.reserve(chr.Bag.Items.size());

        for (const auto& item : chr.Bag.Items) {
            if (item.Id != treasure_item_id) {
                new_items.push_back(item);
            }
        }

        chr.Bag.Items = std::move(new_items);

        uint64_t new_money = static_cast<uint64_t>(chr.Money);
        new_money += thresholds::Value("treasure_award", chr, server_id);

        chr.Money = static_cast<uint32_t>((std::min)(new_money, static_cast<uint64_t>((std::numeric_limits<int32_t>::max)())));
    }

    return out;
}

void PerformReborn(CCharacter& chr, ServerIDType server_id, shelf::StoreOnShelfFunction store_on_shelf, bool emboss_relics) {
    chr.Money -= RebornPrice(chr, server_id);
    StoreOnShelf(server_id, chr, chr.IsWizard(), store_on_shelf);

    // Regular (non-circle) characters keep partial off-sphere experience.
    if (circle::Circle(chr) == 0) {
        switch (chr.MainSkill) {
            case 1: chr.ExpFireBlade = 0; break;
            case 2: chr.ExpWaterAxe = 0; break;
            case 3: chr.ExpAirBludgeon = 0; break;
            case 4: chr.ExpEarthPike = 0; break;
        }

        if (chr.MainSkill != 1) { chr.ExpFireBlade /= 2; }
        if (chr.MainSkill != 2) { chr.ExpWaterAxe /= 2; }
        if (chr.MainSkill != 3) { chr.ExpAirBludgeon /= 2; }
        if (chr.MainSkill != 4) { chr.ExpEarthPike /= 2; }

        if (chr.IsWizard()) {
            WipeSpells(chr);
        }

        if (chr.Deaths == 0) {
            chr.ExpAstralShooting /= 2;
        } else if (!chr.IsWizard()) {
            chr.ExpAstralShooting /= static_cast<int>(server_id + 1);
        } else {
            chr.ExpAstralShooting = 0;
        }
    } else {
        // Circle characters wipe all experience and monster kills.
        ClearMonsterKills(chr);
        chr.ExpFireBlade = chr.ExpWaterAxe = chr.ExpAirBludgeon = chr.ExpEarthPike = chr.ExpAstralShooting = 0;

        if (chr.IsWizard()) {
            WipeSpells(chr);
        }
    }

    CutOffExperienceOnReborn(chr, server_id);

    // Upon reaching NIGHTMARE (leaving HARD), return earned relics to Legends & Pures
    // since they cannot withdraw from shelves. Regular/Ironman characters receive circle
    // relics on `|hell_step` / `|hell<N>` after completing the full circle.
    if (server_id == HARD && (IsLegend(chr) || IsPure(chr))) {
        ReturnEarnedRelics(chr, emboss_relics);
    }
}

void CutOffExperienceOnReborn(CCharacter& chr, ServerIDType server_id) {
    uint32_t limit = thresholds::Value("reborn.experience_cutoff", chr, server_id);
    if (limit == 0) {
        return;
    }

    chr.ExpFireBlade = (std::min)(chr.ExpFireBlade, limit);
    chr.ExpWaterAxe = (std::min)(chr.ExpWaterAxe, limit);
    chr.ExpAirBludgeon = (std::min)(chr.ExpAirBludgeon, limit);
    chr.ExpEarthPike = (std::min)(chr.ExpEarthPike, limit);
    chr.ExpAstralShooting = (std::min)(chr.ExpAstralShooting, limit);
}

void ExperienceLimit(CCharacter& chr, ServerIDType server_id) {
    // Pure mode: on servers 1-5 (EASY..HARD), reset all non-main skills on map exit.
    // On servers 6+ (NIGHTMARE and above), skills behave normally.
    if (IsPure(chr) && server_id <= HARD) {
        switch (chr.MainSkill) {
            case 1: chr.ExpWaterAxe = chr.ExpAirBludgeon = chr.ExpEarthPike = 0; break;
            case 2: chr.ExpFireBlade = chr.ExpAirBludgeon = chr.ExpEarthPike = 0; break;
            case 3: chr.ExpFireBlade = chr.ExpWaterAxe = chr.ExpEarthPike = 0; break;
            case 4: chr.ExpFireBlade = chr.ExpWaterAxe = chr.ExpAirBludgeon = 0; break;
        }
        return;
    }

    uint32_t limit_main = thresholds::Value("experience_limit.main_skill", chr, server_id);
    if (limit_main == 0) {
        return;
    }
    uint32_t limit_secondary = thresholds::Value("experience_limit.secondary", chr, server_id);
    if (limit_secondary == 0) {
        return;
    }

    chr.ExpFireBlade    = (std::min)(chr.ExpFireBlade,    chr.MainSkill == 1 ? limit_main : limit_secondary);
    chr.ExpWaterAxe     = (std::min)(chr.ExpWaterAxe,     chr.MainSkill == 2 ? limit_main : limit_secondary);
    chr.ExpAirBludgeon  = (std::min)(chr.ExpAirBludgeon,  chr.MainSkill == 3 ? limit_main : limit_secondary);
    chr.ExpEarthPike    = (std::min)(chr.ExpEarthPike,    chr.MainSkill == 4 ? limit_main : limit_secondary);
    chr.ExpAstralShooting = (std::min)(chr.ExpAstralShooting, limit_main);
}

} // namespace update_character
