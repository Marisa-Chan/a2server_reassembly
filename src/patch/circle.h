#pragma once

// Tangar "circle" progression system, ported from srvmgr/circle.cpp.
// A player whose name starts with a digit (optionally after '_' or '@')
// belongs to that circle: circle members take extra damage from monsters
// and gain extra experience off their main sphere.
// Setting the clan to "flagellate1".."flagellate7" applies that circle's
// negative effects (extra monster damage) and hell-circle thresholds/reborn
// rules without any of the circle's positives.

#include <cstdint>

#include "../unit.h"

namespace circle {

// The circle number encoded in the unit owner's name, or 0.
int Circle(const Unit* unit);

// Effective circle number used for negative effects (monster damage and
// hell-circle thresholds): max of Circle(unit) and any penalty-only
// clan mode ("flagellate1".."flagellate7").
int32_t PenaltyCircle(const Unit* unit);

// Extra damage multiplier / flat bonus for a circle member, by ServerID.
double Multiplier(int circle_number, int server_id);
int Bonus(int circle_number, int server_id);

// Scales monster damage dealt to circle-member players.
int IncreaseDamage(Unit* attacker, Unit* target, int damage);

// Experience multiplier for a circle member's off-sphere skills.
double ExperienceMultiplier(const Unit* unit);

} // namespace circle
