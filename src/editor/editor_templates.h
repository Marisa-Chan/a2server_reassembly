#pragma once

#include <afxwin.h>
#include <afxtempl.h>
#include <cstdint>

#include "assert_offset.h"
#include "editor/editor_objects.h"

// Human unit template loaded from templates.bin (vtable 46b950, sizeof 0x74)
class HumanTemplate {
public:
    HumanTemplate(); // editor: 434050
    virtual ~HumanTemplate(); // editor: 4340a0

    void Read(CFile* file); // editor: 434100

public:
    CString name;            // +0x04
    int32_t body;            // +0x08
    int32_t reaction;        // +0x0C
    int32_t mind;            // +0x10
    int32_t spirit;          // +0x14
    int32_t health_max;      // +0x18
    int32_t mana_max;        // +0x1C
    int32_t speed;           // +0x20
    int32_t rotation_speed;  // +0x24
    int32_t scan_range;      // +0x28
    int32_t defence;         // +0x2C
    int32_t skill_unarmed;   // +0x30
    int32_t skills[5];       // +0x34..+0x44
    int32_t type_id;         // +0x48
    int32_t face;            // +0x4C
    int32_t gender;          // +0x50
    int32_t charge;          // +0x54
    int32_t relax;           // +0x58
    int32_t token_size;      // +0x5C
    int32_t movement_type;   // +0x60
    int32_t dying_time;      // +0x64
    int32_t server_id;       // +0x68
    CString known_spells;    // +0x6C
    CString equipped_items;  // +0x70
};
ASSERT_SIZE(HumanTemplate, 0x74);
ASSERT_OFFSET(HumanTemplate, name, 0x04);
ASSERT_OFFSET(HumanTemplate, skills, 0x34);
ASSERT_OFFSET(HumanTemplate, type_id, 0x48);
ASSERT_OFFSET(HumanTemplate, server_id, 0x68);
ASSERT_OFFSET(HumanTemplate, known_spells, 0x6C);
ASSERT_OFFSET(HumanTemplate, equipped_items, 0x70);

// Monster unit template loaded from templates.bin (vtable 46b95c, sizeof 0x104)
class MonsterTemplate {
public:
    MonsterTemplate(); // editor: 434310
    virtual ~MonsterTemplate(); // editor: 434390

    void Read(CFile* file); // editor: 434430

public:
    CString name;                    // +0x04
    int32_t body;                    // +0x08
    int32_t reaction;                // +0x0C
    int32_t mind;                    // +0x10
    int32_t spirit;                  // +0x14
    int32_t health_max;              // +0x18
    int32_t health_regeneration;     // +0x1C
    int32_t mana_max;                // +0x20
    int32_t mana_regeneration;       // +0x24
    int32_t speed;                   // +0x28
    int32_t rotation_speed;          // +0x2C
    int32_t vision;                  // +0x30
    int32_t physical_min;            // +0x34
    int32_t physical_max;            // +0x38
    CString attack_type;             // +0x3C
    int32_t attack;                  // +0x40
    int32_t defence;                 // +0x44
    int32_t absorption;              // +0x48
    int32_t charge;                  // +0x4C
    int32_t relax;                   // +0x50
    int32_t protection_magic[5];     // +0x54..+0x64 (fire, water, air, earth, astral)
    int32_t protection_physical[5];  // +0x68..+0x78 (blade, axe, bludgeon, pike, shooting)
    int32_t type_id;                 // +0x7C
    int32_t face;                    // +0x80
    int32_t token_size;              // +0x84
    int32_t movement_type;           // +0x88
    int32_t dying_time;              // +0x8C
    int32_t withdraw;                // +0x90
    int32_t wimpy;                   // +0x94
    int32_t see_invisible;           // +0x98
    int32_t experience;              // +0x9C
    int32_t treasure_gold;           // +0xA0
    int32_t treasure_gold_min;       // +0xA4
    int32_t treasure_gold_max;       // +0xA8
    int32_t treasure_item;           // +0xAC
    int32_t treasure_item_min;       // +0xB0
    int32_t treasure_item_max;       // +0xB4
    int32_t treasure_item_mask;      // +0xB8
    int32_t not_used_0;              // +0xBC
    int32_t not_used_1;              // +0xC0
    int32_t power;                   // +0xC4
    CString spell1_name;             // +0xC8
    int32_t spell_probability1;      // +0xCC
    CString spell2_name;             // +0xD0
    int32_t spell_probability2;      // +0xD4
    CString spell3_name;             // +0xD8
    int32_t spell_probability3;      // +0xDC
    int32_t spell_power;             // +0xE0
    int32_t server_id;               // +0xE4
    CString known_spells;            // +0xE8
    int32_t skill_fire;              // +0xEC
    int32_t skill_water;             // +0xF0
    int32_t skill_air;               // +0xF4
    int32_t skill_earth;             // +0xF8
    int32_t skill_astral;            // +0xFC
    CString equipped_items;          // +0x100
};
ASSERT_SIZE(MonsterTemplate, 0x104);
ASSERT_OFFSET(MonsterTemplate, name, 0x04);
ASSERT_OFFSET(MonsterTemplate, vision, 0x30);
ASSERT_OFFSET(MonsterTemplate, attack_type, 0x3C);
ASSERT_OFFSET(MonsterTemplate, type_id, 0x7C);
ASSERT_OFFSET(MonsterTemplate, face, 0x80);
ASSERT_OFFSET(MonsterTemplate, spell1_name, 0xC8);
ASSERT_OFFSET(MonsterTemplate, spell2_name, 0xD0);
ASSERT_OFFSET(MonsterTemplate, spell3_name, 0xD8);
ASSERT_OFFSET(MonsterTemplate, server_id, 0xE4);
ASSERT_OFFSET(MonsterTemplate, known_spells, 0xE8);
ASSERT_OFFSET(MonsterTemplate, equipped_items, 0x100);

// Script check / instant action entry (sizeof 0x31C)
class LogicItem {
public:
    LogicItem(); // editor: 402550
    LogicItem(const LogicItem& other); // editor: 402590

public:
    char name[64];             // +0x000
    int32_t type_id;           // +0x040
    int32_t id;                // +0x044
    int32_t values[10];        // +0x048
    int32_t param_types[10];   // +0x070
    char param_names[10][64];  // +0x098
    int32_t run_once;          // +0x318
};
ASSERT_SIZE(LogicItem, 0x31C);
ASSERT_OFFSET(LogicItem, type_id, 0x40);
ASSERT_OFFSET(LogicItem, id, 0x44);
ASSERT_OFFSET(LogicItem, values, 0x48);
ASSERT_OFFSET(LogicItem, param_types, 0x70);
ASSERT_OFFSET(LogicItem, param_names, 0x98);
ASSERT_OFFSET(LogicItem, run_once, 0x318);

// Global template lists and current placement templates
extern CArray<HumanTemplate*> g_HumanTemplates;      // editor: 4a3798
extern CArray<MonsterTemplate*> g_MonsterTemplates;  // editor: 4a3780
extern CArray<LogicItem*> g_InstantTemplates;        // editor: 4a37c8
extern CArray<LogicItem*> g_CheckTemplates;          // editor: 4a37b0

extern CUnit* g_CurrentUnitTemplate;                 // editor: 4a39c8
extern CGameObject g_CurrentStructTemplate;          // editor: 4a38b0
