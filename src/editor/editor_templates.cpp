#include "editor/editor_templates.h"

#include <cstring>

CArray<HumanTemplate*> g_HumanTemplates;      // editor: 4a3798
CArray<MonsterTemplate*> g_MonsterTemplates;  // editor: 4a3780
CArray<LogicItem*> g_InstantTemplates;        // editor: 4a37c8
CArray<LogicItem*> g_CheckTemplates;          // editor: 4a37b0

CUnit* g_CurrentUnitTemplate = nullptr;       // editor: 4a39c8
CGameObject g_CurrentStructTemplate;          // editor: 4a38b0

static void ReadLengthPrefixedString(CFile* file, CString& out) {
    uint32_t len = 0;
    char buf[1024];
    file->Read(&len, 4);
    if (len != 0) {
        file->Read(buf, len);
    }
    buf[len] = '\0';
    out = buf;
}

// editor: 434050
HumanTemplate::HumanTemplate() {
}

// editor: 4340a0
HumanTemplate::~HumanTemplate() {
}

// editor: 434100
void HumanTemplate::Read(CFile* file) {
    ReadLengthPrefixedString(file, this->name);
    file->Read(&this->body, 4);
    file->Read(&this->reaction, 4);
    file->Read(&this->mind, 4);
    file->Read(&this->spirit, 4);
    file->Read(&this->health_max, 4);
    file->Read(&this->mana_max, 4);
    file->Read(&this->speed, 4);
    file->Read(&this->rotation_speed, 4);
    file->Read(&this->scan_range, 4);
    file->Read(&this->defence, 4);
    file->Read(&this->skill_unarmed, 4);
    file->Read(&this->skills[0], 4);
    file->Read(&this->skills[1], 4);
    file->Read(&this->skills[2], 4);
    file->Read(&this->skills[3], 4);
    file->Read(&this->skills[4], 4);
    file->Read(&this->type_id, 4);
    file->Read(&this->face, 4);
    file->Read(&this->gender, 4);
    file->Read(&this->charge, 4);
    file->Read(&this->relax, 4);
    file->Read(&this->token_size, 4);
    file->Read(&this->movement_type, 4);
    file->Read(&this->dying_time, 4);
    file->Read(&this->server_id, 4);
    ReadLengthPrefixedString(file, this->known_spells);
    ReadLengthPrefixedString(file, this->equipped_items);
}

// editor: 434310
MonsterTemplate::MonsterTemplate() {
}

// editor: 434390
MonsterTemplate::~MonsterTemplate() {
}

// editor: 434430
void MonsterTemplate::Read(CFile* file) {
    ReadLengthPrefixedString(file, this->name);
    file->Read(&this->body, 4);
    file->Read(&this->reaction, 4);
    file->Read(&this->mind, 4);
    file->Read(&this->spirit, 4);
    file->Read(&this->health_max, 4);
    file->Read(&this->health_regeneration, 4);
    file->Read(&this->mana_max, 4);
    file->Read(&this->mana_regeneration, 4);
    file->Read(&this->speed, 4);
    file->Read(&this->rotation_speed, 4);
    file->Read(&this->vision, 4);
    file->Read(&this->physical_min, 4);
    file->Read(&this->physical_max, 4);
    ReadLengthPrefixedString(file, this->attack_type);
    file->Read(&this->attack, 4);
    file->Read(&this->defence, 4);
    file->Read(&this->absorption, 4);
    file->Read(&this->charge, 4);
    file->Read(&this->relax, 4);
    for (int32_t i = 0; i < 5; ++i) {
        file->Read(&this->protection_magic[i], 4);
    }
    for (int32_t i = 0; i < 5; ++i) {
        file->Read(&this->protection_physical[i], 4);
    }
    file->Read(&this->type_id, 4);
    file->Read(&this->face, 4);
    file->Read(&this->token_size, 4);
    file->Read(&this->movement_type, 4);
    file->Read(&this->dying_time, 4);
    file->Read(&this->withdraw, 4);
    file->Read(&this->wimpy, 4);
    file->Read(&this->see_invisible, 4);
    file->Read(&this->experience, 4);
    file->Read(&this->treasure_gold, 4);
    file->Read(&this->treasure_gold_min, 4);
    file->Read(&this->treasure_gold_max, 4);
    file->Read(&this->treasure_item, 4);
    file->Read(&this->treasure_item_min, 4);
    file->Read(&this->treasure_item_max, 4);
    file->Read(&this->treasure_item_mask, 4);
    file->Read(&this->not_used_0, 4);
    file->Read(&this->not_used_1, 4);
    file->Read(&this->power, 4);
    ReadLengthPrefixedString(file, this->spell1_name);
    file->Read(&this->spell_probability1, 4);
    ReadLengthPrefixedString(file, this->spell2_name);
    file->Read(&this->spell_probability2, 4);
    ReadLengthPrefixedString(file, this->spell3_name);
    file->Read(&this->spell_probability3, 4);
    file->Read(&this->spell_power, 4);
    file->Read(&this->server_id, 4);
    ReadLengthPrefixedString(file, this->known_spells);
    file->Read(&this->skill_fire, 4);
    file->Read(&this->skill_water, 4);
    file->Read(&this->skill_air, 4);
    file->Read(&this->skill_earth, 4);
    file->Read(&this->skill_astral, 4);
    ReadLengthPrefixedString(file, this->equipped_items);
}

// editor: 402550
LogicItem::LogicItem() {
    this->name[0] = '\0';
    this->type_id = 0;
    for (int32_t i = 0; i < 10; ++i) {
        this->values[i] = 0;
        this->param_types[i] = 0;
        this->param_names[i][0] = '\0';
    }
    this->run_once = 0;
}

// editor: 402590
LogicItem::LogicItem(const LogicItem& other) {
    strcpy(this->name, other.name);
    this->type_id = other.type_id;
    for (int32_t i = 0; i < 10; ++i) {
        this->values[i] = other.values[i];
        this->param_types[i] = other.param_types[i];
        strcpy(this->param_names[i], other.param_names[i]);
    }
    this->id = other.id;
    this->run_once = other.run_once;
}
