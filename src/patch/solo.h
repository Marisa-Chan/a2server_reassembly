#pragma once

// Solo / Ironman / Pure / Giga character loot & drop restrictions, ported from
// srvmgr/solo.{h,cpp} (remember_a2server @ 504A99, drop_item_under @ 505E9C,
// drop_item_to_another @ 505EBE, choose_drop_item @ 50597C, drop_gold @ 5060A4,
// ClearStapleCells on map load), with pickup checks deferred to EXEC_PICKUP /
// CollectSackCells instead of replacing orders at click time.

#include <cstdint>

class Player;
class Sack;
class Server;
struct TokenPos;
class Unit;

void RememberA2Server(Server* server);
void ClearStapleCells();
void ClearStapleCell(uint16_t pos_yx);

void PoisonStapleCell(const TokenPos* pos);
void StapleCellOnMobKill(Unit* killed_unit);
Sack* FindSack(uint16_t pos_yx);

bool CanUnitPickUpSack(Unit* unit, const Sack* sack);
bool PrepareUnitSackPickup(Unit* unit, Sack* sack);
bool ChooseDropItem(uint8_t from_type, uint8_t to_type, Unit* unit);
bool HandleDropGoldSolo(Player* player);

bool IsSoloPlayer(const Unit* unit);
bool IsGigaPlayer(const Unit* unit);
bool IsIronPlayer(const Unit* unit);
bool IsPurePlayer(const Unit* unit);
