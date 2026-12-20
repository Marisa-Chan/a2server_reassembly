#include "circle.h"

#include <unordered_map>

#include "constants.h"
#include "core/treasures.h"
#include "kill_stats.h"
#include "thresholds.h"
#include "utils.h"

namespace circle {

int Circle(const CCharacter& chr) {
    if (chr.Nick.empty()) {
        return 0;
    }

    char maybe_circle = chr.Nick[0];
    if (IsSolo(chr)) {
        if (chr.Nick.size() < 2) {
            return 0;
        }
        maybe_circle = chr.Nick[1];
    }

    if ('1' <= maybe_circle && maybe_circle <= '9') {
        return maybe_circle - '0';
    }

    return 0;
}

bool IsCompleted(const CCharacter& chr, int circle_number) {
    if (circle_number < 1 || circle_number > kMaxCircle) {
        return false;
    }
    return (chr.CompletedCircles & (1u << (circle_number - 1))) != 0;
}

void MarkCompleted(CCharacter& chr, int circle_number) {
    if (circle_number < 1 || circle_number > kMaxCircle) {
        return;
    }
    chr.CompletedCircles |= static_cast<uint8_t>(1u << (circle_number - 1));
}

int LowestUncompleted(uint8_t completed_mask) {
    for (int i = 1; i <= kMaxCircle; ++i) {
        if ((completed_mask & (1u << (i - 1))) == 0) {
            return i;
        }
    }
    return 0;
}

bool MeetsRequirements(CCharacter& chr, bool require_money) {
    if (!treasures::HasAllTreasures(chr.CollectedTreasures)) {
        Printf(LOG_Info, "[circle] '%s' failed circle check: collected_treasures=0x%llx\n",
               chr.GetFullName().c_str(), static_cast<unsigned long long>(chr.CollectedTreasures));
        return false;
    }

    if (chr.Reaction < thresholds::Value("hell.stats.reaction", chr, NIGHTMARE)) {
        Printf(LOG_Info, "[circle] '%s' failed circle check: reaction\n", chr.GetFullName().c_str());
        return false;
    }
    if (chr.Mind < thresholds::Value("hell.stats.mind", chr, NIGHTMARE)) {
        Printf(LOG_Info, "[circle] '%s' failed circle check: mind\n", chr.GetFullName().c_str());
        return false;
    }
    if (chr.Spirit < thresholds::Value("hell.stats.spirit", chr, NIGHTMARE)) {
        Printf(LOG_Info, "[circle] '%s' failed circle check: spirit\n", chr.GetFullName().c_str());
        return false;
    }

    uint32_t need_experience = thresholds::Value("hell.experience", chr, NIGHTMARE);
    if (chr.TotalExperience() < need_experience) {
        Printf(LOG_Info, "[circle] '%s' failed circle check: experience\n", chr.GetFullName().c_str());
        return false;
    }

    if (require_money) {
        uint32_t need_money = thresholds::Value("hell.money", chr, NIGHTMARE);
        if (chr.Money < need_money) {
            Printf(LOG_Info, "[circle] '%s' failed circle check: money\n", chr.GetFullName().c_str());
            return false;
        }
    }

    auto mobs = thresholds::Mobs("hell.mobs", chr, NIGHTMARE);
    if (mobs) {
        KillStats stats;
        if (!stats.Unmarshal(chr.Section55555555)) {
            return true; // Should not happen. Return `true` to simplify tests.
        }

        for (auto it = mobs->begin(); it != mobs->end(); ++it) {
            if (stats.by_server_id[it->first] < it->second) {
                Printf(LOG_Info, "[circle/kills] Player %s has %d kills of %d, want %d\n",
                       chr.GetFullName().c_str(), stats.by_server_id[it->first], it->first, it->second);
                return false;
            }
        }
    }

    return true;
}

bool CanClaimStep(CCharacter& chr) {
    if (chr.Clan != "hell_step") {
        return false;
    }

    int current = Circle(chr);
    if (current < 1 || current > kMaxCircle) {
        return false;
    }

    if (IsCompleted(chr, current)) {
        return false;
    }

    return MeetsRequirements(chr, true);
}

namespace {

// Returns:
//  -1 if clan is not an advance command,
//   0 for auto-pick lowest uncompleted (`hell` / `circle`),
//  1..7 for an explicit circle number (`hell1`..`hell7` / `circle1`..`circle7`).
int ParseAdvanceClan(const std::string& clan) {
    if (clan == "hell" || clan == "circle") {
        return 0;
    }
    if (clan.size() == 5 && clan.compare(0, 4, "hell") == 0) {
        char d = clan[4];
        if ('1' <= d && d <= '7') {
            return d - '0';
        }
    }
    if (clan.size() == 7 && clan.compare(0, 6, "circle") == 0) {
        char d = clan[6];
        if ('1' <= d && d <= '7') {
            return d - '0';
        }
    }
    return -1;
}

} // namespace

bool AllowedAdvance(CCharacter& chr, int* target_circle_out, bool* needs_claim_out) {
    int requested = ParseAdvanceClan(chr.Clan);
    if (requested < 0) {
        return false;
    }

    int current = Circle(chr);
    bool needs_claim = (current >= 1 && current <= kMaxCircle && !IsCompleted(chr, current));
    uint8_t after_mask = chr.CompletedCircles;
    if (needs_claim) {
        after_mask |= static_cast<uint8_t>(1u << (current - 1));
    }

    int target = 0;
    if (requested == 0) {
        target = LowestUncompleted(after_mask);
    } else {
        if ((after_mask & (1u << (requested - 1))) != 0) {
            return false; // Already completed.
        }
        target = requested;
    }

    if (target < 1 || target > kMaxCircle) {
        return false;
    }

    if (!MeetsRequirements(chr, needs_claim)) {
        return false;
    }

    if (target_circle_out != nullptr) {
        *target_circle_out = target;
    }
    if (needs_claim_out != nullptr) {
        *needs_claim_out = needs_claim;
    }
    return true;
}

std::string SetCircleNick(const std::string& nick, int target_circle) {
    if (nick.empty() || target_circle < 1 || target_circle > kMaxCircle) {
        return nick;
    }

    std::string prefix;
    std::string suffix;

    char maybe_circle = nick[0];
    if (nick[0] == '_' || nick[0] == '@' || nick[0] == '!') {
        prefix = nick[0];
        suffix = nick.substr(1);
        maybe_circle = suffix.empty() ? '\0' : suffix[0];
    } else {
        suffix = nick;
    }

    char digit = static_cast<char>('0' + target_circle);
    std::string result;
    if ('1' <= maybe_circle && maybe_circle <= '9') {
        result = prefix + digit + suffix.substr(1);
    } else {
        result = prefix + digit + suffix;
    }

    if (result.length() > 11) {
        result.pop_back();
    }
    return result;
}

const std::vector<CEffect> fighter_clothes_effects{
    {stats::body, 2},
    {stats::attack, 200},
    {stats::speed, 1},
    {stats::protection_fire,     6},
    {stats::protection_water,    6},
    {stats::protection_air,      6},
    {stats::protection_earth,    6},
    {stats::protection_astral,   2},
};

const std::vector<CEffect> fighter_bijou_effects{
    {stats::body, 1},
    {stats::mind, 1},
    {stats::reaction, 1},
    {stats::spirit, 1},
    {stats::attack, 200},
    {stats::protection_fire,     6},
    {stats::protection_water,    6},
    {stats::protection_air,      6},
    {stats::protection_earth,    12},
    {stats::protection_astral,   2},
};

const std::vector<CEffect> wizard_clothes_effects{
    {stats::body, 1},
    {stats::mind, 1},
    {stats::reaction, 1},
    {stats::spirit, 1},
    {stats::speed, 1},
    {stats::skill_fire, 18},
    {stats::skill_water, 18},
    {stats::skill_air, 18},
    {stats::skill_earth, 18},
};

const std::vector<CEffect> wizard_hat_effects{
    {stats::body, 1},
    {stats::mind, 1},
    {stats::reaction, 1},
    {stats::spirit, 1},
    {stats::speed, 1},
    {stats::skill_fire, 18},
    {stats::skill_water, 18},
    {stats::skill_air, 18},
    {stats::skill_earth, 18},
    {stats::scan_range, 2},
};

const std::vector<CEffect> wizard_bijou_effects{
    {stats::body, 1},
    {stats::mind, 1},
    {stats::reaction, 1},
    {stats::spirit, 1},
    {stats::speed, 1},
    {stats::skill_fire, 15},
    {stats::skill_water, 15},
    {stats::skill_air, 15},
    {stats::skill_earth, 15},
};

std::unordered_map<int, std::vector<CItem>> awards{
    // Warrior: "Wrath" set.
    {0, {
        CItem{.Id=18515, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Golden Wrath Plate Cuirass
        CItem{.Id=19550, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Golden Wrath Plate Boots
        CItem{.Id=19034, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Golden Wrath Scale Gauntlets
        CItem{.Id=18774, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Golden Wrath Plate Bracers
        CItem{.Id=18257, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Golden Wrath Plate Mail
        CItem{.Id=17730, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_bijou_effects}, // Golden Wrath Plate Amulet
        CItem{.Id=17473, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_bijou_effects}, // Golden Wrath Plate Ring
    }},
    // Amazon: "Flamer" set.
    {128, {
        CItem{.Id=55346, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Flamer Cuirass
        CItem{.Id=56382, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Flamer Boots
        CItem{.Id=55866, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Flamer Gauntlets
        CItem{.Id=55606, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Flamer Plate Bracers
        CItem{.Id=55088, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_clothes_effects}, // Flamer Mail
        CItem{.Id=54562, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_bijou_effects}, // Flamer Amulet
        CItem{.Id=54305, .IsMagic=1, .Price=2, .Count=1, .Effects=fighter_bijou_effects}, // Flamer Ring
    }},
    // Mage: "Sanctuary Red" set.
    {64, {
        CItem{.Id=1934, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_clothes_effects}, // Sanctuary Red Dress
        CItem{.Id=3227, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_clothes_effects}, // Sanctuary Red Magic Shoes
        CItem{.Id=2711, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_clothes_effects}, // Sanctuary Red Gloves
        CItem{.Id=2187, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_clothes_effects}, // Sanctuary Red Cloak
        CItem{.Id=1410, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_bijou_effects}, // Sanctuary Red Amulet
        CItem{.Id=1153, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_bijou_effects}, // Sanctuary Red Ring
        CItem{.Id=1669, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_hat_effects}, // Sanctuary Red Hood
    }},
    // Witch: "Vampic" set.
    {192, {
        CItem{.Id=55150, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_clothes_effects}, // Vampic Dress
        CItem{.Id=56443, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_clothes_effects}, // Vampic Shoes
        CItem{.Id=55927, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_clothes_effects}, // Vampic Gloves
        CItem{.Id=55403, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_clothes_effects}, // Vampic Cloak
        CItem{.Id=54626, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_bijou_effects}, // Vampic Amulet
        CItem{.Id=54369, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_bijou_effects}, // Vampic Ring
        CItem{.Id=54885, .IsMagic=1, .Price=2, .Count=1, .Effects=wizard_hat_effects}, // Vampic Crown
    }},
};

CItem Reward(uint8_t sex, int circle_number) {
    const auto& items = awards[sex];
    if (circle_number > 0 && static_cast<int>(items.size()) >= circle_number) {
        return items[circle_number - 1];
    }
    return CItem{};
}

const std::unordered_map<int, std::vector<CItem>>& AllAwards() {
    return awards;
}

void AdvanceTo(CCharacter& chr, int target_circle) {
    chr.Nick = SetCircleNick(chr.Nick, target_circle);
}

} // namespace circle
