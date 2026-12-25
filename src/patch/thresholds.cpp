// Server-side thresholds adapters over src/core/thresholds.

#include "thresholds.h"

#include "../core/char_tags.h"
#include "../core/fs_util.h"
#include "../director.h"
#include "../player.h"
#include "../unit.h"
#include "circle.h"
#include "tangar_log.h"

namespace thresholds {

const char* const THRESHOLDS_FILE = "../thresholds.cfg";

std::string ResolveThresholdsFile() {
    if (FsIsRegularFile("thresholds.cfg")) {
        return "thresholds.cfg";
    }
    return THRESHOLDS_FILE;
}

namespace {

bool IsFemale(const Unit* unit) {
    return unit->typeId == unit_type::hero_fighter_female || unit->typeId == unit_type::hero_mage_female;
}

} // namespace

CharacterTraits ExtractTraits(const Unit* main_unit) {
    CharacterTraits traits;
    if (main_unit != nullptr) {
        traits.is_female = IsFemale(main_unit);
        traits.is_hell = circle::Circle(main_unit) > 0;
        if (main_unit->pOwner != nullptr) {
            traits.is_legend = char_tags::IsLegendName(main_unit->pOwner->name);
            traits.is_ironman = char_tags::IsIronManName(main_unit->pOwner->name) ||
                                char_tags::IsPureName(main_unit->pOwner->name);
            traits.is_hardcore = (main_unit->pOwner->deaths <= 1);
        }
    }
    if (g_Director != nullptr) {
        traits.server_id = g_Director->config.ServerID;
    }
    return traits;
}

void MaybeReload(const std::string& file_name) {
    std::string error;
    if (thresholds.MaybeReload(file_name, &error)) {
        if (!error.empty()) {
            Printf("Failed to reload thresholds: %s", error.c_str());
        } else {
            Printf("Reloading thresholds");
        }
    }
}

uint32_t Value(const std::string& key, const Unit* main_unit) {
    return thresholds.Value(key, ExtractTraits(main_unit));
}

std::optional<std::unordered_map<uint16_t, int>> Mobs(const std::string& key, const Unit* main_unit) {
    return thresholds.Mobs(key, ExtractTraits(main_unit));
}

} // namespace thresholds
