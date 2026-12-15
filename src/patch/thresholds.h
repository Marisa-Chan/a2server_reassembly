#pragma once

// Server-side adapters over the shared core Thresholds engine.

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

#include "../core/thresholds.h"

class Unit;

namespace thresholds {

extern const char* const THRESHOLDS_FILE;
std::string ResolveThresholdsFile();

CharacterTraits ExtractTraits(const Unit* main_unit);
void MaybeReload(const std::string& file_name);
uint32_t Value(const std::string& key, const Unit* main_unit);
std::optional<std::unordered_map<uint16_t, int>> Mobs(const std::string& key, const Unit* main_unit);

} // namespace thresholds
