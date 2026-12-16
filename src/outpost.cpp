#include "outpost.h"
#include "director.h"

#include "game_app.h"
#include "group.h"
#include "net.h"
#include "player.h"
#include "server.h"
#include "unit.h"
#include "world.h"
#ifndef A2CLIENT
#include "patch/flags.h"
#endif

IMPLEMENT_SERIALIZABLE(Outpost, Building, 1);

// 54326a (client: 52a1e8)
Outpost::Outpost() {
    this->Reset();
}

// 5432df (client: 52a25d)
Outpost::Outpost(TokenPos* pos) : Building(pos) {
    this->Reset();
}

// 54335a (client: 52a2d8) - Initializes fields.
void Outpost::Reset() {
    this->tiles_mask = 0;
    this->group_id = 0;
    this->repop_delay = 120;
    this->repop_countdown = 0;
    this->script_id = -1;
    this->spread = 0;
    this->is_awaiting_repop = 0;
    this->has_quest_kill = 0;
    this->has_quest_intercept = 0;
}

// 5433ca (client: 52a348)
Outpost::~Outpost() {
    auto pos = this->units_copy.unit_list.begin();
    while (pos != this->units_copy.unit_list.end()) {
        Unit* u = *pos++;
        delete u;
    }
}

// 54361e (client: 52a3cb)
void Outpost::FillUnits(Group* group) {
    this->units_original.unit_list.clear();
    this->units_copy.unit_list.clear();

    auto it = group->unit_list.begin();
    while (it != group->unit_list.end()) {
        Unit* unit = *it++;
        this->units_original.AddTail(unit);
        if (unit->IsHumanoid()) { // IsHumanoid
            Human* human = new Human();
            human->CopyFrom((Humanoid*)unit);
            this->units_copy.AddTail(human);
        } else {
            Unit* unit_copy = new Unit();
            unit_copy->CopyFrom(unit);
            this->units_copy.AddTail(unit_copy);
        }
    }
}

// 5438ed (client: 52a524)
void Outpost::RegenTick() {
    Building::RegenTick();

    Group* found_group = nullptr;

    if (!this->is_awaiting_repop) {
        // Scan units_original: wait until all units have decayed to bones (>= 3).
        // If any unit has an AI-override owner with magic marker, postpone repop.
        auto pos = this->units_original.unit_list.begin();
        while (pos != this->units_original.unit_list.end()) {
            Unit* u = *pos++;
            if (u->decay < Unit::DECAY_BONES) {
                return; // At least one unit has not yet decayed; wait longer.
            }

            Player* p = u->pOwner;
#ifndef A2CLIENT
            if (p != nullptr && p->is_ai == 0 && (p->flags & 0xFF001000u) == GMF_GODMODE) {
#else
            if (p != nullptr && p->is_ai == 0 && p->hat_player_id == 0xF6D04773u && p->flags == 4) {
#endif
                this->repop_countdown = 32000; // 32000 tick delay
                return;
            }
        }

        this->is_awaiting_repop = 1;
    }

    // Decrement timer; only continue when countdown hits zero.
    if (this->repop_countdown-- >= 1) {
        return;
    }

    // Countdown reached zero: finalize corpse decay for remaining units.
    {
        auto pos = this->units_original.unit_list.begin();
        while (pos != this->units_original.unit_list.end()) {
            Unit* u = *pos++;
            if (u->decay < Unit::DECAY_REMOVED) {
                this->hp = -601;
                u->DecayTick();
            }
        }
    }

    // Find the group associated with this outpost in the owner's group list.
    {
        auto pos = this->pOwner->group_list->groups.begin();
        while (pos != this->pOwner->group_list->groups.end()) {
            Group* g = *pos++;
            if (g->group_id == this->group_id) {
                found_group = g;
                if (!g->unit_list.empty()) {
                    return; // Group still has live units; don't respawn yet.
                }
                break;
            }
        }
    }

    // Create a fresh group if none was found.
    if (found_group == nullptr) {
        found_group = new Group();
        found_group->group_id = this->group_id;
        this->pOwner->group_list->groups.push_back(found_group);
    }

    // Spawn units into the group and place them on the map.
    this->RestoreOriginalUnits(found_group);
}

// 57c4f0 (client: 54d610)
int32_t Outpost::IsOutpost() {
    return 1;
}

// 543ec3 (client: 52a72f) - Repop the group.
void Outpost::RestoreOriginalUnits(Group* group) {
    auto original_it = this->units_original.unit_list.begin();
    Unit* unit_original = nullptr;
    if (original_it != this->units_original.unit_list.end()) {
        unit_original = *original_it++;
    }
    auto copy_it = this->units_copy.unit_list.begin();
    Unit* unit_copy = nullptr;
    if (copy_it != this->units_copy.unit_list.end()) {
        unit_copy = *copy_it++;
    }

    while (unit_original != nullptr) {
        // Detach the original unit from the server's global unit list.
        std::list<Unit*>& server_units = g_Director->server->object_lists->units_list->unit_list;
        auto found = ListFind(server_units, unit_original);
        if (found != server_units.end()) {
            server_units.erase(found);
        }

        if (unit_copy->IsHumanoid()) {
            ((Humanoid*)unit_original)->CopyFrom((Humanoid*)unit_copy);
        } else {
            unit_original->CopyFrom(unit_copy);
        }
        unit_original->sent_to_mask = 0;

        int32_t placed;
        if (this->spread != 0) {
            placed = unit_original->PlaceOnMap(this->position->GetX(), this->position->GetY(), this->spread);
        } else {
            placed = unit_original->PlaceOnMap(unit_original->position->GetX(), unit_original->position->GetY(), 0);
        }

        if (placed != 0) {
            this->is_awaiting_repop = 0;
            this->repop_countdown = this->repop_delay;
            g_Director->server_units->AddTailTokenId(unit_original);
            group->AddUnit(unit_original);
            this->pOwner->unit_list->AddTail(unit_original);
            g_Director->net_main.SendUnitUpdate(unit_original, nullptr,
                                UNIT_UPD_NAME | UNIT_UPD_HP | UNIT_UPD_MP | UNIT_UPD_HP_MP_MAX | UNIT_UPD_DIR_POS | UNIT_UPD_TYPE_FACE | UNIT_UPD_OWNER | UNIT_UPD_SERVER_ID,
                                EQUIP_SLOTS_ALL, 0, 0);
        } else {
            // Keep unit_original owned by units_list so it is not orphaned on unload.
            if (!ListContains(server_units, unit_original)) {
                server_units.push_back(unit_original);
            }
        }

        unit_original = (original_it != this->units_original.unit_list.end()) ? *original_it++ : nullptr;
        unit_copy = (copy_it != this->units_copy.unit_list.end()) ? *copy_it++ : nullptr;
    }

    group->has_quest_kill = this->has_quest_kill;
    group->has_quest_intercept = this->has_quest_intercept;
    g_Director->world->PlaceRespawnedGroup(group, 0);
    if (this->script_id >= 0) {
        g_Director->world->DoScriptInstID(this->script_id);
    }
}
