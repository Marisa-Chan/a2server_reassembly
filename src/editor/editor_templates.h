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
    CString name;       // +0x04
    int32_t field_08;   // +0x08
    int32_t field_0c;   // +0x0C
    int32_t field_10;   // +0x10
    int32_t field_14;   // +0x14
    int32_t field_18;   // +0x18
    int32_t field_1c;   // +0x1C
    int32_t field_20;   // +0x20
    int32_t field_24;   // +0x24
    int32_t field_28;   // +0x28
    int32_t field_2c;   // +0x2C
    int32_t field_30;   // +0x30
    int32_t skills[5];  // +0x34..+0x44
    int32_t type_id;    // +0x48
    int32_t field_4c;   // +0x4C
    int32_t field_50;   // +0x50
    int32_t field_54;   // +0x54
    int32_t field_58;   // +0x58
    int32_t field_5c;   // +0x5C
    int32_t field_60;   // +0x60
    int32_t field_64;   // +0x64
    int32_t server_id;  // +0x68
    CString str_6c;     // +0x6C
    CString str_70;     // +0x70
};
ASSERT_SIZE(HumanTemplate, 0x74);
ASSERT_OFFSET(HumanTemplate, name, 0x04);
ASSERT_OFFSET(HumanTemplate, skills, 0x34);
ASSERT_OFFSET(HumanTemplate, type_id, 0x48);
ASSERT_OFFSET(HumanTemplate, server_id, 0x68);
ASSERT_OFFSET(HumanTemplate, str_6c, 0x6C);
ASSERT_OFFSET(HumanTemplate, str_70, 0x70);

// Monster unit template loaded from templates.bin (vtable 46b95c, sizeof 0x104)
class MonsterTemplate {
public:
    MonsterTemplate(); // editor: 434310
    virtual ~MonsterTemplate(); // editor: 434390

    void Read(CFile* file); // editor: 434430

public:
    CString name;       // +0x04
    int32_t field_08;   // +0x08
    int32_t field_0c;   // +0x0C
    int32_t field_10;   // +0x10
    int32_t field_14;   // +0x14
    int32_t field_18;   // +0x18
    int32_t field_1c;   // +0x1C
    int32_t field_20;   // +0x20
    int32_t field_24;   // +0x24
    int32_t field_28;   // +0x28
    int32_t field_2c;   // +0x2C
    int32_t vision;     // +0x30
    int32_t field_34;   // +0x34
    int32_t field_38;   // +0x38
    CString str_3c;     // +0x3C
    int32_t field_40;   // +0x40
    int32_t field_44;   // +0x44
    int32_t field_48;   // +0x48
    int32_t field_4c;   // +0x4C
    int32_t field_50;   // +0x50
    int32_t field_54;   // +0x54
    int32_t field_58;   // +0x58
    int32_t field_5c;   // +0x5C
    int32_t field_60;   // +0x60
    int32_t field_64;   // +0x64
    int32_t field_68;   // +0x68
    int32_t field_6c;   // +0x6C
    int32_t field_70;   // +0x70
    int32_t field_74;   // +0x74
    int32_t field_78;   // +0x78
    int32_t type_id;    // +0x7C
    int32_t face;       // +0x80
    int32_t field_84;   // +0x84
    int32_t field_88;   // +0x88
    int32_t field_8c;   // +0x8C
    int32_t field_90;   // +0x90
    int32_t field_94;   // +0x94
    int32_t field_98;   // +0x98
    int32_t field_9c;   // +0x9C
    int32_t field_a0;   // +0xA0
    int32_t field_a4;   // +0xA4
    int32_t field_a8;   // +0xA8
    int32_t field_ac;   // +0xAC
    int32_t field_b0;   // +0xB0
    int32_t field_b4;   // +0xB4
    int32_t field_b8;   // +0xB8
    int32_t field_bc;   // +0xBC
    int32_t field_c0;   // +0xC0
    int32_t field_c4;   // +0xC4
    CString str_c8;     // +0xC8
    int32_t field_cc;   // +0xCC
    CString str_d0;     // +0xD0
    int32_t field_d4;   // +0xD4
    CString str_d8;     // +0xD8
    int32_t field_dc;   // +0xDC
    int32_t field_e0;   // +0xE0
    int32_t server_id;  // +0xE4
    CString str_e8;     // +0xE8
    int32_t field_ec;   // +0xEC
    int32_t field_f0;   // +0xF0
    int32_t field_f4;   // +0xF4
    int32_t field_f8;   // +0xF8
    int32_t field_fc;   // +0xFC
    CString str_100;    // +0x100
};
ASSERT_SIZE(MonsterTemplate, 0x104);
ASSERT_OFFSET(MonsterTemplate, name, 0x04);
ASSERT_OFFSET(MonsterTemplate, vision, 0x30);
ASSERT_OFFSET(MonsterTemplate, str_3c, 0x3C);
ASSERT_OFFSET(MonsterTemplate, type_id, 0x7C);
ASSERT_OFFSET(MonsterTemplate, face, 0x80);
ASSERT_OFFSET(MonsterTemplate, str_c8, 0xC8);
ASSERT_OFFSET(MonsterTemplate, str_d0, 0xD0);
ASSERT_OFFSET(MonsterTemplate, str_d8, 0xD8);
ASSERT_OFFSET(MonsterTemplate, server_id, 0xE4);
ASSERT_OFFSET(MonsterTemplate, str_e8, 0xE8);
ASSERT_OFFSET(MonsterTemplate, str_100, 0x100);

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
