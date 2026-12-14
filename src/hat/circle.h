#pragma once

#include <unordered_map>

#include "CCharacter.h"

namespace circle {

// Price to go for a new circle.
const int price = 1 * 1000 * 1000 * 1000;

// Return the current circle of the character. Everybody starts at circle 0.
int Circle(const CCharacter& chr);

// Can this character go to the next circle?
bool Allowed(CCharacter& chr);

// Return the reward item for the given circle.
CItem Reward(uint8_t sex, int circle);

const std::unordered_map<int, std::vector<CItem>>& AllAwards();

// Advance to a new circle: rename character.
void Advance(CCharacter& chr);

// Multiplier for treasures on circles at NIGHTMARE and above. Returns 1.0 for non-circle characters.
double TreasureMultiplier(const CCharacter& chr);

} // namespace circle
