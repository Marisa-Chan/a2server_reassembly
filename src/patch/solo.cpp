// Solo / Ironman / Pure / Giga character loot & drop restrictions, ported from
// srvmgr/solo.cpp (drop_item_under @ 505E9C, drop_item_to_another @ 505EBE,
// choose_drop_item @ 50597C, drop_gold @ 5060A4, ClearStapleCells on map load),
// with pickup checks deferred to EXEC_PICKUP / CollectSackCells instead of
// replacing orders at click time.

#include "solo.h"

#include "../game_app.h"
#include "../eye.h"
#include "../inventory.h"
#include "../item.h"
#include "../map_stuff.h"
#include "../net.h"
#include "../player.h"
#include "../sack.h"
#include "../server.h"
#include "../token.h"
#include "../unit.h"
#include "config_new.h"
#include "tangar_log.h"

#include <unordered_map>

namespace {

constexpr uint32_t kPoisonedStaple = 0;

// Solo-characters are allowed to pick up bags only from the stapled cells (from mobs they've killed).
// When a monster leaves a new bag, this cell is stapled with the character ID (hat_char_id1) of the last-hit player.
// If several different characters killed mobs in the same cell without picking up a bag, the staple is poisoned (0).
// If a player adds an item to a staple bag (by dying or moving an item), the staple is also poisoned.
std::unordered_map<uint16_t, uint32_t> staple_cells;

void ClearStaplesForChar(uint32_t char_id)
{
    for (auto it = staple_cells.begin(); it != staple_cells.end();) {
        if (it->second == char_id) {
            it = staple_cells.erase(it);
        } else {
            ++it;
        }
    }
}

bool GigaAllowedToPickup(const Item* item, ServerIDType server_id)
{
    if (item == nullptr) {
        return false;
    }

    if (item->item_id == ItemId::QUEST_TREASURE) { // Treasures can be picked up always.
        return true;
    }

    if (server_id >= QUEST_T1) {
        // At quest maps we allow picking up quest items.
        return item->worth == 2 && !item->_effects.empty();
    }

    return false;
}

// Refresh the inventory cached at the client (taken from around 00503663 -> 00519221).
void RefreshPlayerInventory(Unit* unit)
{
    if (unit == nullptr) {
        return;
    }
    g_NetStru1_main.SendUnitUpdate(unit, unit->pOwner, 0xFFFFFFFFu, 0x0FFB, 0, 0);
}

} // namespace

// Characters with `@` as the first letter of the name are in the solo mode.
bool IsIronPlayer(const Unit* unit)
{
    return unit != nullptr && !unit->name.IsEmpty() && unit->name[0] == '@';
}

bool IsPurePlayer(const Unit* unit)
{
    return unit != nullptr && !unit->name.IsEmpty() && unit->name[0] == '!';
}

// Giga-players --- solo players which get reverted to checkpoint if they die.
bool IsGigaPlayer(const Unit* unit)
{
    return unit != nullptr && !unit->name.IsEmpty() && unit->name[0] == '_';
}

// All solo characters.
bool IsSoloPlayer(const Unit* unit)
{
    return IsIronPlayer(unit) || IsGigaPlayer(unit) || IsPurePlayer(unit);
}

void ClearStapleCells()
{
    staple_cells.clear();
}

void ClearStapleCell(uint16_t pos_yx)
{
    staple_cells.erase(pos_yx);
}

bool CanUnitPickUpSack(Unit* unit, const Sack* sack)
{
    if (!IsSoloPlayer(unit)) {
        return true;
    }

    if (unit == nullptr || unit->pOwner == nullptr || sack == nullptr || sack->position == nullptr) {
        return false;
    }

    if (static_cast<int16_t>(unit->pOwner->player_id) < 16 || unit != unit->pOwner->main_unit) {
        return false;
    }

    const uint32_t char_id = unit->pOwner->hat_char_id1;
    if (char_id == kPoisonedStaple) {
        return false;
    }

    uint16_t yx = sack->position->CompatGetYX();
    auto staple_it = staple_cells.find(yx);
    if (staple_it == staple_cells.end() || staple_it->second != char_id) {
        return false;
    }

    if (IsGigaPlayer(unit) && EASY < Config::ServerID) {
        if (sack->inventory == nullptr) {
            return false;
        }

        bool allowed = false;
        for (auto it = sack->inventory->items.begin(); it != sack->inventory->items.end();) {
            const Item* item = *it++;
            if (GigaAllowedToPickup(item, Config::ServerID)) {
                allowed = true;
                break;
            }
        }
        if (!allowed) {
            return false;
        }
    }

    return true;
}

bool PrepareUnitSackPickup(Unit* unit, Sack* sack)
{
    if (!CanUnitPickUpSack(unit, sack)) {
        return false;
    }

    // Giga-players are allowed to pick up only certain items: strip forbidden items and gold right before pickup.
    if (IsGigaPlayer(unit) && EASY < Config::ServerID) {
        uint16_t yx = sack->position->CompatGetYX();
        Printf("[giga] character %s picks up bag at %d. It had %d items and %d money",
               static_cast<const char*>(unit->name),
               static_cast<int>(yx),
               static_cast<int>(static_cast<int32_t>(sack->inventory->items.size())),
               static_cast<int>(sack->money));

        int32_t position = 0;
        auto it = sack->inventory->items.begin();
        while (it != sack->inventory->items.end()) {
            auto next_it = it;
            Item* item = *next_it++;

            if (!GigaAllowedToPickup(item, Config::ServerID)) {
                Printf("[giga] deleting item in sack at position %d: id=%d, amount=%d, price=%d, effects total=%d",
                       position,
                       static_cast<int>(item->item_id),
                       static_cast<int>(item->count),
                       static_cast<int>(item->worth),
                       static_cast<int>(static_cast<int32_t>(item->_effects.size())));
                Item* removed = sack->inventory->TakeItemAt(position, item->count);
                delete removed;
                it = next_it;
            } else {
                Printf("[giga] leaving item in sack at position %d: id=%d, amount=%d, price=%d, effects total=%d",
                       position,
                       static_cast<int>(item->item_id),
                       static_cast<int>(item->count),
                       static_cast<int>(item->worth),
                       static_cast<int>(static_cast<int32_t>(item->_effects.size())));
                it = next_it;
                ++position;
            }
        }

        sack->money = 0;
    }

    return true;
}

void PoisonStapleCell(const TokenPos* pos)
{
    if (!pos) {
        return;
    }
    staple_cells[pos->YX.val] = kPoisonedStaple;
}

Sack* FindSack(uint16_t pos_yx)
{
    if (MapStuff_Instance == nullptr) {
        return nullptr;
    }
    return MapStuff_Instance->GetSackInCell(pos_yx);
}

void StapleCellOnMobKill(Unit* killed_unit)
{
    if (!killed_unit || !killed_unit->position) {
        return;
    }

    uint16_t position = killed_unit->position->YX.val;

    Unit* killer = killed_unit->last_hit_by;
    if (killer == nullptr || killer->pOwner == nullptr || killer->pOwner->player_id < 16 || killer->pOwner->hat_char_id1 == kPoisonedStaple) {
        staple_cells[position] = kPoisonedStaple;
        return;
    }

    const uint32_t killer_id = killer->pOwner->hat_char_id1;

    // Solo players must kill mobs with their main character: a kill by a summon/undead
    // (any non-main unit) wipes all uncollected staples for that character and poisons this cell.
    if (killer != killer->pOwner->main_unit) {
        ClearStaplesForChar(killer_id);
        staple_cells[position] = kPoisonedStaple;
        return;
    }

    bool sack_exists_here = FindSack(position) != nullptr;

    // If there's no sack, staple the cell with the killer character. Even if the cell was previously stapled with another character.
    if (sack_exists_here) {
        // An existing sack on this cell is only safe if it was already stapled to this exact character.
        auto staple_it = staple_cells.find(position);
        if (staple_it == staple_cells.end() || staple_it->second != killer_id) {
            staple_cells[position] = kPoisonedStaple;
            return;
        }
    }

    staple_cells[position] = killer_id;
}

// 50597C
bool ChooseDropItem(uint8_t from_type, uint8_t to_type, Unit* unit)
{
    if (to_type == 3 && (from_type == 1 || from_type == 2)) {
        if (IsGigaPlayer(unit) || IsPurePlayer(unit)) {
            Printf("[giga-drop] %d->%d for player %s is not allowed",
                   static_cast<int>(from_type),
                   static_cast<int>(to_type),
                   static_cast<const char*>(unit->name));

            // Refresh player's inventory so that client knows that nothing was dropped.
            RefreshPlayerInventory(unit);

            return true;
        }
    }

    return false;
}

// 5060A4
bool HandleDropGoldSolo(Player* player)
{
    if (player && player->main_unit) {
        Unit* main_unit = player->main_unit;
        if (IsGigaPlayer(main_unit) || IsPurePlayer(main_unit)) {
            Printf("[giga-drop] dropping gold for player %s is not allowed",
                   static_cast<const char*>(main_unit->name));

            // Refresh player's inventory so that client knows that nothing was dropped.
            RefreshPlayerInventory(main_unit);

            return true;
        }
    }

    return false;
}
