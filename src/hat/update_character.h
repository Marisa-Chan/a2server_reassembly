#pragma once

#include <cstdint>
#include <unordered_map>

#include "CCharacter.h"
#include "server_id.h"
#include "shelf.h"

namespace update_character {

struct ConsumedTreasures {
    int count = 0;
    uint64_t unique_mask = 0;
};

bool HasKillsForReborn(CCharacter& chr, ServerIDType server_id);

// Reset monster kills for reborn restriction.
void ClearMonsterKills(CCharacter& chr);

// Apply unique treasures on NIGHTMARE+ to `chr.CollectedTreasures` and raise stats
// up to the corresponding target caps.
void DrinkTreasure(CCharacter& chr, ServerIDType server_id, uint64_t treasure_mask);

// Perform explicit one-time Ascension when `chr.Clan == "ascend"` on Circle 0
// with all 31 unique treasures collected. Shelves gear (+ Crown/Staff for
// non-challenge chars) to NIGHTMARE and resets the character to 1/1/1/1
// (0 exp, cleared kills & collected_treasures).
// Returns true if Ascension was triggered on this call.
bool TryAscend(CCharacter& chr, ServerIDType server_id, shelf::StoreOnShelfFunction store_on_shelf, bool emboss_relics = true);

// Checks if the legend character has newly completed a server's unique treasure set (S6-S10).
const char* NightmareCheckpoint(const CCharacter& chr, uint64_t treasures_before);

void SaveTreasurePoints(int character_id, ServerIDType server_id, unsigned int points);

void VisitShelf(CCharacter& chr, ServerIDType server_id);

// Wipe mage's spells: remove all spells, leave only healing and the main skill arrow.
void WipeSpells(CCharacter& chr);

// Store bag (and optionally dress) + money on the shelf. For Legends and Pures,
// relics are stripped before shelving so they never leak to cabinet 0 while
// non-relic gear & gold continue to go to cabinet 0.
void StoreOnShelf(ServerIDType server_id, CCharacter& chr, bool store_dress, shelf::StoreOnShelfFunction store_on_shelf);

// Restore any missing DB-earned relics (completed circles 1..7 + ascension)
// directly into `chr.Bag` for Legend and Pure characters reaching NIGHTMARE.
void ReturnEarnedRelics(CCharacter& chr, bool emboss_relics = true);

bool IsAttemptingReborn(const CCharacter& chr, ServerIDType server_id);
bool MeetsRebornCriteria(CCharacter& chr, ServerIDType server_id, int have_treasures);
void FailReborn(CCharacter& chr, ServerIDType server_id);
uint32_t RebornPrice(const CCharacter& chr, ServerIDType server_id);
void PerformReborn(CCharacter& chr, ServerIDType server_id, shelf::StoreOnShelfFunction store_on_shelf, bool emboss_relics = true);

ConsumedTreasures ConsumeTreasures(CCharacter& chr, ServerIDType server_id);
void CutOffExperienceOnReborn(CCharacter& chr, ServerIDType server_id);
void ExperienceLimit(CCharacter& chr, ServerIDType server_id);

} // namespace update_character
