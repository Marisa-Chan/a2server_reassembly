#include "eye.h"

#include <cstddef>
#include <cstring>

#include "director.h"
#include "map_stuff.h"
#include "server.h"
#include "unit.h"


// 58be86 (client: 55b336)
UnitEye::UnitEye() {
    memset(this, 0, sizeof(UnitEye));
    this->path_mask = path_mask::land;
    this->rotation_speed = 16;
    this->static_age = 0xff;
    this->scan_radius_base = 5;
}

void UnitEye::Serialize(BinaryArchive& ar) {
    static_assert(offsetof(UnitEye, gap_0x79) + sizeof(UnitEye::gap_0x79) == 0x7C,
                  "UnitEye POD prefix must be 0x7C bytes");
    static_assert(offsetof(UnitEye, gap_0xb2) + sizeof(UnitEye::gap_0xb2) - offsetof(UnitEye, guard_cell) == 0x34,
                  "UnitEye POD suffix must be 0x34 bytes");
    if (ar.IsStoring()) {
        ar.Write(this, 0x7C);
        ar << g_Director->server->GetSavePtrId(this->target_unit);
        ar.Write(&this->guard_cell, 0x34);
    } else {
        ar.Read(this, 0x7C);
        uint32_t target_id = 0;
        ar >> target_id;
        this->target_unit = Server::SavedKeyToPtr<Unit>(target_id);
        ar.Read(&this->guard_cell, 0x34);
    }
}

// 58c00e (client: 55b4be)
uint8_t UnitEye::GetFacingHalf() {
    return (uint8_t)(this->facing + 8) >> 4;
}

// 5925c9 (client: 561a79)
void UnitEye::SetPathMaskByMovement(Unit* unit) {
    uint8_t movement_type = unit->MovementType();
    if (movement_type == 1) {
        this->path_mask = path_mask::land;
    } else if (movement_type == 2) {
        this->path_mask = path_mask::amphibious;
    } else if (movement_type == 3) {
        this->path_mask = path_mask::flying;
    }
}

// 59367d (client: 562b2d)
int UnitEye::CheckRotation(Unit* unit, uint8_t* out_dir, uint8_t eye0, uint8_t angle) {
    if (angle == this->target_facing) {
        return 0;
    }
    *out_dir = this->turn_steps;
    return 1;
}

// 5a4e83 (client: 572ff3)
UnitAiState::UnitAiState() {
    memset(this, 0, sizeof(UnitAiState));
    this->seeInvisible = 1;
    this->tick16 = 65500;
    this->positions_list = new std::list<uint16_t>();
}

// 5a4f30 (client: 5730a0)
UnitAiState::~UnitAiState() {
    delete this->positions_list;
    this->positions_list = nullptr;
}

// 5b031b (client: 57e48b)
void UnitAiState::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->anchor_pos.val;
        ar << this->patrol_waypoint.val;
        ar << this->patrol_reanchor;
        ar << this->cast_action;
        ar << this->ai_state;
        ar << this->command_to;
        ar << g_Director->server->GetSavePtrId(this->attack_target);
        ar << g_Director->server->GetSavePtrId(this->follow_target);
        ar << this->max_range;
        ar << this->action_ticks;
        ar << this->tick16;
        ar << g_Director->server->GetSavePtrId(this->approach_target);
        ar.Write(this->gap_0x1c, sizeof(this->gap_0x1c));
        ar << g_Director->server->GetSavePtrId(this->auto_target);
        ar << this->x;
        ar << this->y;
        ar << g_Director->server->GetSavePtrId(this->cast_target);
        ar.Write(this->gap_0x2c, sizeof(this->gap_0x2c));
        ar << g_Director->server->GetSavePtrId(this->spell);
        ar.Write(this->gap_0x34, sizeof(this->gap_0x34));
        ar << this->gap_0x38;
        ar << this->cast_pos;
        ar.Write(this->gap_0x3e, sizeof(this->gap_0x3e));
        ar << this->withdraw;
        ar << this->wimpy;
        ar.Write(this->gap_0x48, sizeof(this->gap_0x48));
        ar << this->wimpy_level;
        ar.Write(this->gap_0x4d, sizeof(this->gap_0x4d));
        ar << this->has_command;
        ar << this->engaged;
        ar << this->retaliate_pos;
        ar << this->retaliate_ticks;
        ar << this->gap_0x5b;
        ar << this->cast_is_area;
        ar << this->action_done;
        ar << this->gap_0x64;
        ar << g_Director->server->GetSavePtrId(this->enter_building);
        ar << this->gap_0x6c;
        ar << this->range;
        ar << this->seeInvisible;
        ar.Write(this->gap_0x72, sizeof(this->gap_0x72));
        ar << this->spell_id;
        ar.Write(this->gap_0x79, sizeof(this->gap_0x79));
        ar.Write(this->known_spells, sizeof(this->known_spells));
        ar.Write(this->known_spell_probabilities, sizeof(this->known_spell_probabilities));
        ar << g_Director->server->GetSavePtrId(this->last_attacker);
        ar << this->tick;
        ar << this->attack_move_pos;
        ar << this->wander_ticks;
        ar << this->gap_0x9f;
        ar << this->wander_pos;
        ar.Write(this->gap_0xa2, sizeof(this->gap_0xa2));
        ar << this->autobuff_spell_id;
        ar << this->autobuff_tick;
        ar << this->hits_taken;
        ar << this->teleport_pos.val;
        ar.Write(this->gap_0xb2, sizeof(this->gap_0xb2));
        uint32_t list_ptr_placeholder = 0;
        ar << list_ptr_placeholder;
        SerializePodList(ar, *this->positions_list);
    } else {
        if (this->positions_list != nullptr) {
            delete this->positions_list;
            this->positions_list = nullptr;
        }
        uint32_t ptr_id = 0;
        ar >> this->anchor_pos.val;
        ar >> this->patrol_waypoint.val;
        ar >> this->patrol_reanchor;
        ar >> this->cast_action;
        ar >> this->ai_state;
        ar >> this->command_to;
        ar >> ptr_id;
        this->attack_target = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> ptr_id;
        this->follow_target = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> this->max_range;
        ar >> this->action_ticks;
        ar >> this->tick16;
        ar >> ptr_id;
        this->approach_target = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar.Read(this->gap_0x1c, sizeof(this->gap_0x1c));
        ar >> ptr_id;
        this->auto_target = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> this->x;
        ar >> this->y;
        ar >> ptr_id;
        this->cast_target = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar.Read(this->gap_0x2c, sizeof(this->gap_0x2c));
        ar >> ptr_id;
        this->spell = Server::SavedKeyToPtr<Spell>(ptr_id);
        ar.Read(this->gap_0x34, sizeof(this->gap_0x34));
        ar >> this->gap_0x38;
        ar >> this->cast_pos;
        ar.Read(this->gap_0x3e, sizeof(this->gap_0x3e));
        ar >> this->withdraw;
        ar >> this->wimpy;
        ar.Read(this->gap_0x48, sizeof(this->gap_0x48));
        ar >> this->wimpy_level;
        ar.Read(this->gap_0x4d, sizeof(this->gap_0x4d));
        ar >> this->has_command;
        ar >> this->engaged;
        ar >> this->retaliate_pos;
        ar >> this->retaliate_ticks;
        ar >> this->gap_0x5b;
        ar >> this->cast_is_area;
        ar >> this->action_done;
        ar >> this->gap_0x64;
        ar >> ptr_id;
        this->enter_building = Server::SavedKeyToPtr<Building>(ptr_id);
        ar >> this->gap_0x6c;
        ar >> this->range;
        ar >> this->seeInvisible;
        ar.Read(this->gap_0x72, sizeof(this->gap_0x72));
        ar >> this->spell_id;
        ar.Read(this->gap_0x79, sizeof(this->gap_0x79));
        ar.Read(this->known_spells, sizeof(this->known_spells));
        ar.Read(this->known_spell_probabilities, sizeof(this->known_spell_probabilities));
        ar >> ptr_id;
        this->last_attacker = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> this->tick;
        ar >> this->attack_move_pos;
        ar >> this->wander_ticks;
        ar >> this->gap_0x9f;
        ar >> this->wander_pos;
        ar.Read(this->gap_0xa2, sizeof(this->gap_0xa2));
        ar >> this->autobuff_spell_id;
        ar >> this->autobuff_tick;
        ar >> this->hits_taken;
        ar >> this->teleport_pos.val;
        ar.Read(this->gap_0xb2, sizeof(this->gap_0xb2));
        uint32_t ignored_list_ptr = 0;
        ar >> ignored_list_ptr;
        this->positions_list = new std::list<uint16_t>();
        SerializePodList(ar, *this->positions_list);
    }
}
