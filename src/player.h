#ifndef PLAYER_H
#define PLAYER_H

#include <cstdint>

#include <afx.h>
#include "assert_offset.h"
#include <afxtempl.h>


class UnitList;
struct GroupList;

struct AutoCastSettings {
    enum Mask : uint8_t {
        TARGET_OWN      = 0x01,
        TARGET_ALLIES   = 0x02,
        TARGET_NEUTRAL  = 0x04,
        TARGET_MASK     = 0x07,

        TIER_LOW        = 0x08, // min: heal, shield
        TIER_MEDIUM_BIT = 0x10, // mid: bless, haste
        TIER_HIGH_BIT   = 0x20, // max: protection, invisibility
        TIER_MEDIUM     = TIER_LOW | TIER_MEDIUM_BIT,                  // 0x18
        TIER_HIGH       = TIER_LOW | TIER_MEDIUM_BIT | TIER_HIGH_BIT,  // 0x38
        TIER_MASK       = 0x38,

        ALL             = 0xFF,
    };

    union {
        uint8_t raw;
        struct {
            uint8_t own_units     : 1; // [0] 0x01
            uint8_t allied_units  : 1; // [1] 0x02
            uint8_t neutral_units : 1; // [2] 0x04
            uint8_t tier_low      : 1; // [3] 0x08
            uint8_t tier_medium   : 1; // [4] 0x10
            uint8_t tier_high     : 1; // [5] 0x20
            uint8_t unused        : 2; // [7:6]
        };
    };

    AutoCastSettings() = default;
    constexpr AutoCastSettings(uint8_t v) : raw(v) {}
    constexpr operator uint8_t() const { return this->raw; }
    AutoCastSettings& operator|=(uint8_t v) { this->raw |= v; return *this; }
    AutoCastSettings& operator&=(uint8_t v) { this->raw &= v; return *this; }
};
ASSERT_SIZE(AutoCastSettings, 1);

struct Settings {
    uint8_t some_fields[0x1f];
    uint8_t formation;
    AutoCastSettings autobuff_mask;
    uint8_t more_fields[3];

public:
    Settings(); // 5a5047 (client: 5731b7)
    void Serialize(CArchive& ar); // 5b051f (client: 57e68f)
};
ASSERT_OFFSET(Settings, autobuff_mask, 0x20);
ASSERT_SIZE(Settings, 0x24);

class Unit;
class Human;

class Player : public CObject {
public: // VTable at 0060f140.

    DECLARE_SERIAL(Player);

    virtual ~Player(); // 53442f (client: 51fbc2)
    virtual void Serialize(CArchive& ar); // 55b343 (client: 536ee7)

public:
    uint16_t player_id;
    uint8_t gap_0x6[2];
    uint32_t token_id;
    uint8_t gap_0xc[4];
    uint32_t hat_player_id;
    uint32_t flags;
    CString name;
    CString str;
    int32_t gap_0x20;
    UnitList* unit_list;
    GroupList* group_list;
    uint32_t is_ai; // 1 for AI players, 0 for human players.
    uint16_t vision_sharing_id; // This player's ID in a vision-sharing bitmask.
    uint16_t vision_sharing_mask; // This player's vision-sharing bitmask.
    Settings* settings;
    Human* main_unit;
    int32_t money;
    uint8_t mission_result;
    uint8_t is_in_world;
    uint8_t is_logged_in;
    uint8_t is_active;
    uint8_t kill_stats[2560]; // Indexed by monster type ID.
    uint8_t color_slot;
    uint8_t has_cd;
    uint8_t gap_0xa46[2];
    uint32_t monster_kills;
    uint32_t player_kills;
    int32_t drop_deadline_tick16;
    uint32_t deaths;
    int32_t frags; // signed in the binary: decremented on a death and compared against frag_limit with JL (556d9a, 556e4a)
    uint32_t mana_percent;
    uint32_t quest_ai;
    uint32_t respawn_requested;
    int32_t shout_cooldown;
    uint32_t team_ready;
    uint32_t team; // Team play: 0 for blue team, 1 for red team.
    uint16_t building_entered_from_yx;
    uint8_t gap_0xa76;
    uint8_t gap_0xa77;
    CString login;
    uint32_t last_save_tick;
    uint32_t hat_char_id1;
    uint32_t hat_char_id2;
    int32_t min_server_level;
    int32_t max_server_level;
    uint32_t afk_expire_tick;
    uint32_t afk_notify_tick;
    uint8_t gm_level;
    uint8_t gap_0xa99[7];

public:
    Player(); // 534118 (client: 51f914)

public:
    void AddMoney(int32_t amount, uint32_t notify_flag); // 534ac1 (client: 51fe74)
    void KillAllUnits(); // 5346ac (client: 51fd40) - Kill all of this player's units on the map
    void StartAfkTimer(); // 534b17 (client: none) - Initialize inactivity timer (sets this+0A90h/0A94h from GetTickCount)
    void ResetAfkTimer(); // 534b59 (client: none) - Reset inactivity timer and notify CHlDriver

    void Deactivate(); // 534778 (client: 51fda1)

    void RemoveUnitFromGroup(Unit* unit); // 5347a1 (client: 51fdca) - Remove a unit from this player's unit list (PlayerRemoveUnit)
    void RemoveUnit(Unit* unit); // 534a74 (client: 51fe27)
};

ASSERT_OFFSET(Player, flags, 0x14);
ASSERT_OFFSET(Player, kill_stats, 0x44);
ASSERT_OFFSET(Player, min_server_level, 0xa88);
ASSERT_SIZE(Player, 0xaa0);


namespace ExperienceTable {
    void InitTable(); // 53069e (client: 51c460)
    int32_t __cdecl GetLevel(uint32_t ex); // 5306ea (client: 51c4ac)
    int32_t __cdecl GetExp(uint32_t lvl); // 530726 (client: 51c4e8)
}


#endif
