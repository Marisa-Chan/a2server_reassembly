#pragma once

#include <cstdint>
#include <functional>

#include "CCharacter.h"

extern CItem ascension_staff;
extern CItem ascension_crown;

bool IsRelic(const CItem& item);

uint32_t ReadSigil(const CItem& item);
bool EmbossSigil(CItem& item, uint32_t sigil);

// ClaimedRelics returns how many copies of `item_id` the character has
// legitimately earned, strictly from DB-backed `chr.Ascended` and
// `chr.CompletedCircles` (bits 0..6 for circles 1..7).
int ClaimedRelics(const CCharacter& chr, uint16_t item_id);
// Overload accepting an explicit `ascended` count (convenience for tests/DB queries).
int ClaimedRelics(const CCharacter& chr, int ascended, uint16_t item_id);

uint32_t BestowSigil(const CCharacter& chr);

void RestoreRelics(bool dry_run);
