#include "thresholds.h"

#include <cstring>
#include <fstream>

#include "circle.h"
#include "thresholds.generated.h"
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

bool LoadAndSaveDefaultThresholds(const std::string& out_path,
                                  bool fatal_write_error,
                                  std::string* error_out) {
    try {
        Printf(LOG_Info, "[thresholds] Loading thresholds\n");
        thresholds.LoadFromContent(default_thresholds);

        Printf(LOG_Info, "[thresholds] Saving thresholds for servers to %s\n", out_path.c_str());
        std::ofstream f_out(out_path.c_str());
        f_out.write(default_thresholds, static_cast<std::streamsize>(std::strlen(default_thresholds)));
        if (!f_out) {
            if (fatal_write_error) {
                Printf(LOG_Error, "[thresholds] failed to write threshold settings to %s\n", out_path.c_str());
                if (error_out != nullptr) {
                    *error_out = "Failed to write threshold settings to " + out_path;
                }
                return false;
            }
            Printf(LOG_Warning, "[thresholds] Warning: failed to write %s\n", out_path.c_str());
        }
        f_out.close();

        Printf(LOG_Info, "[thresholds] Thresholds OK\n");
        return true;
    } catch (const ParseException& e) {
        Printf(LOG_Error, "Thresholds: %s\n", e.what());
        if (error_out != nullptr) {
            *error_out = std::string("Thresholds parse error: ") + e.what();
        }
        return false;
    }
}

} // namespace thresholds
