#pragma once

// HAT-side adapters over the shared core Thresholds engine.

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

#include "CCharacter.h"
#include "core/thresholds.h"
#include "server_id.h"

namespace thresholds {

CharacterTraits ExtractTraits(const CCharacter& chr, ServerIDType server_id);
uint32_t Value(const std::string& key, const CCharacter& chr, ServerIDType server_id);
std::optional<std::unordered_map<uint16_t, int>> Mobs(const std::string& key, const CCharacter& chr, ServerIDType server_id);

} // namespace thresholds
