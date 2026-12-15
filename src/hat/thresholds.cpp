#include "thresholds.h"

#include "circle.h"
#include "utils.h"

namespace thresholds {

CharacterTraits ExtractTraits(const CCharacter& chr, ServerIDType server_id) {
    CharacterTraits traits;
    traits.is_female = chr.IsFemale();
    traits.is_hell = circle::Circle(chr) > 0;
    traits.is_legend = IsLegend(chr);
    traits.is_ironman = IsIronMan(chr);
    traits.is_hardcore = (chr.Deaths <= 1);
    traits.server_id = server_id;
    return traits;
}

uint32_t Value(const std::string& key, const CCharacter& chr, ServerIDType server_id) {
    uint32_t value = thresholds.Value(key, ExtractTraits(chr, server_id));
    Printf(LOG_Info, "[thresholds] Picked value %u at key '%s' for character '%s' on s%d\n",
           value, key.c_str(), chr.GetFullName().c_str(), server_id);
    return value;
}

std::optional<std::unordered_map<uint16_t, int>> Mobs(const std::string& key, const CCharacter& chr, ServerIDType server_id) {
    Printf(LOG_Info, "[thresholds] Picking mobs at key '%s' for character '%s' on s%d\n",
           key.c_str(), chr.GetFullName().c_str(), server_id);
    return thresholds.Mobs(key, ExtractTraits(chr, server_id));
}

} // namespace thresholds
