// Solo / Ironman / Pure / Giga character loot & drop restrictions, ported from
// srvmgr/solo.cpp (remember_a2server @ 504A99, drop_item_under @ 505E9C,
// drop_item_to_another @ 505EBE, choose_drop_item @ 50597C, drop_gold @ 5060A4,
// ClearStapleCells on map load), with pickup checks deferred to EXEC_PICKUP /
// CollectSackCells instead of replacing orders at click time.

#include "solo.h"

#include "../game_app.h"
#include "../eye.h"
#include "../inventory.h"
#include "../item.h"
#include "../net.h"
#include "../player.h"
#include "../sack.h"
#include "../server.h"
#include "../token.h"
#include "../unit.h"
#include "config_new.h"
#include "tangar_log.h"

#include <string>
#include <unordered_map>

namespace {

// Solo-characters are allowed to pick up bags only from the stapled cells (from mobs they've killed).
// When a monster leaves a new bag, this cell is stapled with the ID of last-hit player.
// If several different players killed mobs in the same cell without picking up a bag, the staple is poisoned (set to -1).
// If a player adds an item to a staple bag (by dying or moving an item), the staple is also poisoned.
std::unordered_map<uint16_t, int8_t> staple_cells;

// Names of characters that have stapled cells. If the name changes, that's due to relogin, so we remove all staples.
std::unordered_map<int8_t, std::string> staple_char_names;

Server* a2server_instance = nullptr;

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
        return item->worth == 2 && !item->_effects.IsEmpty();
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

// If the player's name has changed, it means that the player has logged out and another one logged in.
// The player ID is reused, but we should clear all staples for the logged-out player.
void CheckStaplesForReloggedCharacter(Unit* unit)
{
    if (!unit || !unit->pOwner) {
        return;
    }

    const int8_t player_id = static_cast<int8_t>(unit->pOwner->player_id);
    const char* unit_name = static_cast<const char*>(unit->name);
    auto stapled_name_it = staple_char_names.find(player_id);
    if (stapled_name_it == staple_char_names.end()) {
        staple_char_names[player_id] = unit_name;
        return;
    }

    if (stapled_name_it->second != unit_name) {
        staple_char_names.erase(stapled_name_it);
        staple_char_names[player_id] = unit_name;

        for (auto it = staple_cells.begin(); it != staple_cells.end();) {
            if (it->second == player_id) {
                it = staple_cells.erase(it);
            } else {
                ++it;
            }
        }
    }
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

// 504A99
void RememberA2Server(Server* server)
{
    if (a2server_instance != server) {
        Printf("remembering a2server instance: now 0x%x", reinterpret_cast<unsigned int>(server));
        a2server_instance = server;
    }
}

void ClearStapleCells()
{
    staple_cells.clear();
    staple_char_names.clear();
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

    CheckStaplesForReloggedCharacter(unit);

    uint16_t yx = sack->position->CompatGetYX();
    auto staple_it = staple_cells.find(yx);
    if (staple_it == staple_cells.end() ||
        staple_it->second < 16 ||
        static_cast<int32_t>(staple_it->second) != static_cast<int32_t>(static_cast<int16_t>(unit->pOwner->player_id))) {
        return false;
    }

    if (IsGigaPlayer(unit) && EASY < Config::ServerID) {
        if (sack->inventory == nullptr) {
            return false;
        }

        bool allowed = false;
        for (POSITION it = sack->inventory->items.GetHeadPosition(); it != nullptr;) {
            const Item* item = sack->inventory->items.GetNext(it);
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
               static_cast<int>(sack->inventory->items.GetCount()),
               static_cast<int>(sack->money));

        int32_t position = 0;
        POSITION it = sack->inventory->items.GetHeadPosition();
        while (it != nullptr) {
            POSITION next_it = it;
            Item* item = sack->inventory->items.GetNext(next_it);

            if (!GigaAllowedToPickup(item, Config::ServerID)) {
                Printf("[giga] deleting item in sack at position %d: id=%d, amount=%d, price=%d, effects total=%d",
                       position,
                       static_cast<int>(item->item_id),
                       static_cast<int>(item->count),
                       static_cast<int>(item->worth),
                       static_cast<int>(item->_effects.GetCount()));
                Item* removed = sack->inventory->TakeItemAt(position, item->count);
                delete removed;
                it = next_it;
            } else {
                Printf("[giga] leaving item in sack at position %d: id=%d, amount=%d, price=%d, effects total=%d",
                       position,
                       static_cast<int>(item->item_id),
                       static_cast<int>(item->count),
                       static_cast<int>(item->worth),
                       static_cast<int>(item->_effects.GetCount()));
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
    staple_cells[pos->YX.val] = -1;
}

Sack* FindSack(uint16_t pos_yx)
{
    Server* server = a2server_instance;

    if (server == nullptr) {
        Printf("[staple]: nullptr a2server");
        return nullptr; // Likely there are no sacks yet.
    }

    ServerObjectLists* server_struct = server->object_lists;
    if (server_struct == nullptr) {
        Printf("[staple]: nullptr server_struct");
        return nullptr; // Likely there are no sacks yet.
    }

    SackList* sacks = server_struct->sack_list;
    if (sacks == nullptr || sacks->list.IsEmpty()) {
        return nullptr;
    }

    for (POSITION pos = sacks->list.GetHeadPosition(); pos != nullptr;) {
        Sack* sack = sacks->list.GetNext(pos);
        if (sack != nullptr && sack->position != nullptr && sack->position->YX.val == pos_yx) {
            return sack;
        }
    }

    return nullptr;
}

void StapleCellOnMobKill(Unit* killed_unit)
{
    if (!killed_unit || !killed_unit->position) {
        return;
    }

    int8_t staple_with = -1;
    if (killed_unit->last_hit_by && killed_unit->last_hit_by->pOwner &&
        static_cast<int16_t>(killed_unit->last_hit_by->pOwner->player_id) >= 16) {
        staple_with = static_cast<int8_t>(killed_unit->last_hit_by->pOwner->player_id);
    }

    uint16_t position = killed_unit->position->YX.val;

    bool sack_exists_here = FindSack(position) != nullptr;

    // If there's no sack, staple the cell with the killer player. Even if the cell was previously stapled with other players.
    if (sack_exists_here) {
        // An existing sack on this cell is only safe if it was already stapled to this exact player.
        auto staple_it = staple_cells.find(position);
        if (staple_it == staple_cells.end() || staple_it->second != staple_with) {
            staple_with = -1;
        }
    }

    CheckStaplesForReloggedCharacter(killed_unit->last_hit_by);

    staple_cells[position] = staple_with;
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
