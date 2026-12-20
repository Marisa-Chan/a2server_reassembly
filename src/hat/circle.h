#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "CCharacter.h"

namespace circle {

constexpr int kMaxCircle = 7;
constexpr uint8_t kAllCirclesMask = 0x7F; // Bits 0..6 for circles 1..7.

// Price to claim a circle relic (1B gold).
const uint32_t price = 1 * 1000 * 1000 * 1000;

// Return the current circle of the character. Everybody starts at circle 0.
int Circle(const CCharacter& chr);

bool IsCompleted(const CCharacter& chr, int circle_number);
void MarkCompleted(CCharacter& chr, int circle_number);
int LowestUncompleted(uint8_t completed_mask);

// Check whether the character meets endgame circle completion requirements
// (all 31 unique treasures, maxed R/M/S, experience, tier-5 mob kills, and
// optionally 1B gold).
bool MeetsRequirements(CCharacter& chr, bool require_money);

// True if the character requested `|hell_step` on an unclaimed circle 1..7
// and meets all requirements including 1B gold.
bool CanClaimStep(CCharacter& chr);

// Check if the character requested `|hell` / `|hell<1..7>` (or `|circle` /
// `|circle<1..7>`) to enter an uncompleted circle and meets all requirements.
// Outputs the target circle (1..7) and whether the current circle's relic also
// needs to be claimed as part of advancing.
bool AllowedAdvance(CCharacter& chr, int* target_circle_out, bool* needs_claim_out);

// Return the reward item for the given circle (1..7).
CItem Reward(uint8_t sex, int circle_number);

const std::unordered_map<int, std::vector<CItem>>& AllAwards();

// Set the character's nickname prefix to target_circle (1..7).
std::string SetCircleNick(const std::string& nick, int target_circle);
void AdvanceTo(CCharacter& chr, int target_circle);

} // namespace circle
