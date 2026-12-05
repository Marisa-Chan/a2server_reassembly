#ifndef EYE_H
#define EYE_H

#include <cstdint>

#include "assert_offset.h"
#include <afxtempl.h>
#include "token.h"


class Building;
class Spell;
class Unit;


// UnitEye: some fields might be unused. Dumping them all as is for now.
struct UnitEye {
    uint8_t facing; // Current angle.
    uint8_t target_facing; // Intent angle.
    uint8_t gap_0x2[3];
    uint8_t path_mask;
    uint16_t next_cell;
    uint8_t scan_radius_base;
    uint8_t static_age;
    uint8_t rotation_speed;
    uint8_t gap_0xb[0x2d];
    uint8_t gap_0x38;
    uint8_t gap_0x39[0x33];
    uint32_t moving_to;
    uint16_t reserved_cell;
    uint16_t tile_move_time; // Effective speed?
    PosYX static_path_cell;
    PosYX move_target;
    uint8_t dynamic_age;
    uint8_t gap_0x79[3];
    Unit* target_unit;
    PosYX guard_cell;
    uint8_t place_x; // X position
    uint8_t place_y; // Y position
    uint8_t place_x_sub; // XX sub-cell position
    uint8_t place_y_sub; // YY sub-cell position
    uint8_t placed_x;
    uint8_t placed_y;
    uint8_t placed_x_sub;
    uint8_t placed_y_sub;
    uint16_t static_path_len;
    PosYX dynamic_path_cell;
    uint8_t gap_0x8e[2];
    uint32_t target_reached;
    PosYX dynamic_path_target;
    PosYX dynamic_path_origin;
    uint32_t order_arrived;
    uint8_t gap_0x9c;
    uint8_t turn_tick;
    uint8_t gap_0x9e[2];
    uint32_t turning;
    uint8_t turn_steps;
    uint8_t gap_0xa5[3];
    uint16_t move_speed;
    uint16_t move_step_total;
    uint16_t move_step_index;
    uint16_t move_dir;
    int8_t move_dx;
    int8_t move_dy;
    uint8_t gap_0xb2[2];

public:
    UnitEye(); // 58be86 (client: 55b336)
    uint8_t GetFacingHalf(); // 58c00e (client: 55b4be)
    void SetPathMaskByMovement(Unit* unit); // 5925c9 (client: 561a79)
    int CheckRotation(Unit* unit, uint8_t* out_dir, uint8_t eye0, uint8_t eye1); // 59367d (client: 562b2d)
};
ASSERT_OFFSET(UnitEye, dynamic_age, 0x78);
ASSERT_OFFSET(UnitEye, place_x, 0x82);
ASSERT_SIZE(UnitEye, 0xb4);

struct UnitAiState {
    enum Action : uint8_t {
        ACTION_NONE           = 0,
        ACTION_MOVE           = 1,
        ACTION_ATTACK         = 2,
        ACTION_APPROACH_UNIT  = 4,
        ACTION_CHASE_ATTACK   = 5,
        ACTION_TURN_ATTACK    = 6,
        ACTION_PICKUP         = 7,
        ACTION_CAST_UNIT      = 8,
        ACTION_CAST_POS       = 9,
        ACTION_TURN           = 10,
        ACTION_IDLE_FIDGET    = 11,
        ACTION_GATHER_LOOT    = 12,
        ACTION_ENTER_BUILDING = 15,
    };

    PosYX anchor_pos;
    PosYX patrol_waypoint;
    uint32_t patrol_reanchor;
    uint8_t cast_action;
    uint8_t ai_state;
    uint16_t command_to;
    Unit* attack_target;
    Unit* follow_target;
    uint8_t max_range;
    uint8_t action_ticks;
    uint16_t tick16;
    Unit* approach_target;
    uint8_t gap_0x1c[4];
    Unit* auto_target;
    uint16_t x;
    uint16_t y;
    Unit* cast_target;
    uint8_t gap_0x2c[4];
    Spell* spell;
    uint8_t gap_0x34[4];
    uint32_t gap_0x38;
    uint16_t cast_pos;
    uint8_t gap_0x3e[2];
    uint32_t withdraw;
    uint32_t wimpy;
    uint8_t gap_0x48[4];
    uint8_t wimpy_level;
    uint8_t gap_0x4d[3];
    uint32_t has_command;
    uint32_t engaged;
    uint16_t retaliate_pos;
    uint8_t retaliate_ticks;
    uint8_t gap_0x5b;
    uint32_t cast_is_area;
    uint32_t action_done;
    uint32_t gap_0x64;
    Building* enter_building;
    uint32_t gap_0x6c;
    uint8_t range;
    uint8_t seeInvisible;
    uint8_t gap_0x72[6];
    uint8_t spell_id;
    uint8_t gap_0x79[3];
    uint32_t known_spells[3];
    uint32_t known_spell_probabilities[3];
    Unit* last_attacker;
    uint32_t tick;
    uint16_t attack_move_pos;
    uint8_t wander_ticks;
    uint8_t gap_0x9f;
    uint16_t wander_pos;
    uint8_t gap_0xa2[2];
    uint32_t autobuff_spell_id; // Last targeted spell_id cast on this unit via BeginAutobuffCast (retail DoAutobuff checks `!= spell::bless` on all 7 buffs due to a copy-paste bug).
    uint32_t autobuff_tick;
    int32_t hits_taken;
    PosYX teleport_pos;
    uint8_t gap_0xb2[2];
    CList<uint16_t>* positions_list;

public:
    UnitAiState(); // 5a4e83 (client: 572ff3)
    ~UnitAiState(); // 5a4f30 (client: 5730a0)
    void Serialize(CArchive& ar); // 5b031b (client: 57e48b)
};
ASSERT_OFFSET(UnitAiState, known_spells, 0x7c);
ASSERT_SIZE(UnitAiState, 0xb8);


#endif
