#pragma once

// Canonical definitions for the 31 unique endgame treasures across servers 6-10
// (NIGHTMARE through QUEST_T4). Each treasure item (QUEST_TREASURE, ID 3667)
// in an .alm map carries modifier `itemlore` (38) with value 1..31, mapping to
// bit (id - 1) in a 64-bit `collected_treasures` bitmask.

#include <cstdint>
#include <string>
#include <vector>

#include "../constants.h"
#include "core/server_id.h"

namespace treasures {

constexpr uint8_t kTreasureModifierId = modifier::itemlore; // Item lore, unused in vanilla.
constexpr int32_t kTotalUniqueTreasures = 31;

constexpr uint64_t kServer6Mask  = ((1ULL << 8) - 1ULL) << 0;  // 0x000000FF: IDs  1..8  (8 unique: 4 maps x 2)
constexpr uint64_t kServer7Mask  = ((1ULL << 5) - 1ULL) << 8;  // 0x00001F00: IDs  9..13 (5 unique levels)
constexpr uint64_t kServer8Mask  = ((1ULL << 6) - 1ULL) << 13; // 0x0007E000: IDs 14..19 (6 unique: 2 maps x 3)
constexpr uint64_t kServer9Mask  = ((1ULL << 9) - 1ULL) << 19; // 0x0FF80000: IDs 20..28 (9 unique: 3 maps x 3)
constexpr uint64_t kServer10Mask = ((1ULL << 3) - 1ULL) << 28; // 0x70000000: IDs 29..31 (3 unique: 3 maps x 1)

constexpr uint64_t kAllTreasuresMask =
    kServer6Mask | kServer7Mask | kServer8Mask | kServer9Mask | kServer10Mask;

static_assert(kAllTreasuresMask == ((1ULL << kTotalUniqueTreasures) - 1ULL), "Treasure masks must partition bits 0..30");
static_assert((kServer6Mask & kServer7Mask) == 0 && (kServer7Mask & kServer8Mask) == 0 &&
              (kServer8Mask & kServer9Mask) == 0 && (kServer9Mask & kServer10Mask) == 0,
              "Treasure server masks must not overlap");

struct TreasureDef {
    uint8_t id; // 1..31
    ServerIDType server_id;
    const char* map_label;
};

inline const TreasureDef kTreasureDefs[kTotalUniqueTreasures] = {
    // Server 6: NIGHTMARE (6_horror)
    {  1, NIGHTMARE, "Crossroads (Dragon)" },
    {  2, NIGHTMARE, "Crossroads (Bat)" },
    {  3, NIGHTMARE, "Forbidden Lands (Dragon)" },
    {  4, NIGHTMARE, "Forbidden Lands (Bat)" },
    {  5, NIGHTMARE, "Heaven (Dragon)" },
    {  6, NIGHTMARE, "Heaven (Bat)" },
    {  7, NIGHTMARE, "WS Ruined (Dragon)" },
    {  8, NIGHTMARE, "WS Ruined (Bat)" },
    // Server 7: QUEST_T1 (7_t1 - 5 unique levels)
    {  9, QUEST_T1,  "Astral" },
    { 10, QUEST_T1,  "Havec" },
    { 11, QUEST_T1,  "Rara Avis" },
    { 12, QUEST_T1,  "Rodion" },
    { 13, QUEST_T1,  "Formication" },
    // Server 8: QUEST_T2 (8_t2)
    { 14, QUEST_T2,  "DarkLand (NW Dragon)" },
    { 15, QUEST_T2,  "DarkLand (Necro)" },
    { 16, QUEST_T2,  "DarkLand (SE Dragon)" },
    { 17, QUEST_T2,  "RandTomb (Sheep)" },
    { 18, QUEST_T2,  "RandTomb (Ogre)" },
    { 19, QUEST_T2,  "RandTomb (Orc)" },
    // Server 9: QUEST_T3 (9_t3)
    { 20, QUEST_T3,  "Citadel (Troll)" },
    { 21, QUEST_T3,  "Citadel (Skeleton)" },
    { 22, QUEST_T3,  "Citadel (Necro)" },
    { 23, QUEST_T3,  "Life (Ogre)" },
    { 24, QUEST_T3,  "Life (Skeleton)" },
    { 25, QUEST_T3,  "Life (Orc)" },
    { 26, QUEST_T3,  "Niagara (SW Skeleton)" },
    { 27, QUEST_T3,  "Niagara (E Skeleton)" },
    { 28, QUEST_T3,  "Niagara (Orc)" },
    // Server 10: QUEST_T4 (10_t4)
    { 29, QUEST_T4,  "Grave" },
    { 30, QUEST_T4,  "Kill The Dead" },
    { 31, QUEST_T4,  "Mount Horror" },
};

inline bool IsValidId(uint8_t id) {
    return id >= 1 && id <= static_cast<uint8_t>(kTotalUniqueTreasures);
}

inline uint64_t BitForId(uint8_t id) {
    if (!IsValidId(id)) {
        return 0;
    }
    return 1ULL << (id - 1);
}

inline const TreasureDef* FindById(uint8_t id) {
    if (!IsValidId(id)) {
        return nullptr;
    }
    return &kTreasureDefs[id - 1];
}

inline int32_t Popcount(uint64_t mask) {
    int32_t count = 0;
    while (mask != 0) {
        mask &= (mask - 1);
        ++count;
    }
    return count;
}

inline bool HasAllTreasures(uint64_t collected_mask) {
    return (collected_mask & kAllTreasuresMask) == kAllTreasuresMask;
}

struct TargetStats {
    uint8_t body;
    uint8_t reaction;
    uint8_t mind;
    uint8_t spirit;
};

// Computes deterministic target stats from the collected unique treasures mask.
// Order-independent across servers 6-10:
//   S6 (8):  Body     50 -> 55 (male) / 56 (female) (for base Body >= 50)
//   S7 (5):  Mind     +4 each  (50 -> 70)
//   S8 (6):  Spirit   +20*k/6  (50 -> 70)
//   S9 (9):  Reaction +20*k/9  (50 -> 70)
//   S10 (3): Mind/Spirit/Reaction +2 each (70 -> 76)
inline TargetStats ComputeTargetStats(uint64_t collected_mask, bool is_female) {
    const uint8_t max_body = is_female ? 56 : 55;
    const int32_t s6 = Popcount(collected_mask & kServer6Mask);
    const int32_t s7 = Popcount(collected_mask & kServer7Mask);
    const int32_t s8 = Popcount(collected_mask & kServer8Mask);
    const int32_t s9 = Popcount(collected_mask & kServer9Mask);
    const int32_t s10 = Popcount(collected_mask & kServer10Mask);

    TargetStats out{};
    out.body = (s6 > 0) ? static_cast<uint8_t>(50 + ((max_body - 50) * s6) / 8) : 0;
    out.mind = (s7 > 0 || s10 > 0) ? static_cast<uint8_t>(50 + 4 * s7 + 2 * s10) : 0;
    out.spirit = (s8 > 0 || s10 > 0) ? static_cast<uint8_t>(50 + (20 * s8) / 6 + 2 * s10) : 0;
    out.reaction = (s9 > 0 || s10 > 0) ? static_cast<uint8_t>(50 + (20 * s9) / 9 + 2 * s10) : 0;
    return out;
}

// Computes the new Body stat after collecting Server 6 treasures (`s6_before` -> `s6_after`).
// - When `current_body < 50` (e.g. a Witch starting at 1 or Amazon at 25), climbs smoothly
//   toward `max_body` across the remaining S6 treasures without jumping straight to 50.
// - When `current_body >= 50`, uses the order-independent S6 target curve (`50 -> 55/56`)
//   without ever lowering existing Body (e.g. a legacy Fighter at 54 stays 54 until treasure 8).
inline uint8_t NextBodyAfterS6(uint8_t current_body, int32_t s6_before, int32_t s6_after, bool is_female) {
    const uint8_t max_body = is_female ? 56 : 55;
    if (s6_after <= s6_before || current_body >= max_body || s6_before >= 8) {
        return current_body;
    }
    if (current_body < 50) {
        const int32_t remaining = 8 - s6_before;
        const int32_t gained = s6_after - s6_before;
        const int32_t deficit = static_cast<int32_t>(max_body) - static_cast<int32_t>(current_body);
        return static_cast<uint8_t>(current_body + (deficit * gained) / remaining);
    }
    const uint8_t target = static_cast<uint8_t>(50 + ((max_body - 50) * s6_after) / 8);
    return (target > current_body) ? target : current_body;
}

// Formats a concise human-readable list of missing treasures (grouped by map
// prefix or individual labels) for #reborn / #hell.
inline std::vector<std::string> MissingTreasureNames(uint64_t collected_mask) {
    std::vector<std::string> missing;
    for (int32_t i = 0; i < kTotalUniqueTreasures; ++i) {
        const TreasureDef& def = kTreasureDefs[i];
        if ((collected_mask & BitForId(def.id)) == 0) {
            missing.emplace_back(def.map_label);
        }
    }
    return missing;
}

} // namespace treasures
