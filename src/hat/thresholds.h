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

// Loads embedded default thresholds, writes them to `out_path`, and returns false on parse failure
// (or write failure when `fatal_write_error` is true).
bool LoadAndSaveDefaultThresholds(const std::string& out_path,
                                  bool fatal_write_error,
                                  std::string* error_out = nullptr);

} // namespace thresholds
