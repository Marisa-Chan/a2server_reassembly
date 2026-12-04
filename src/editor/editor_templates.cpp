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
    file->Read(&this->field_08, 4);
    file->Read(&this->field_0c, 4);
    file->Read(&this->field_10, 4);
    file->Read(&this->field_14, 4);
    file->Read(&this->field_18, 4);
    file->Read(&this->field_1c, 4);
    file->Read(&this->field_20, 4);
    file->Read(&this->field_24, 4);
    file->Read(&this->field_28, 4);
    file->Read(&this->field_2c, 4);
    file->Read(&this->field_30, 4);
    file->Read(&this->skills[0], 4);
    file->Read(&this->skills[1], 4);
    file->Read(&this->skills[2], 4);
    file->Read(&this->skills[3], 4);
    file->Read(&this->skills[4], 4);
    file->Read(&this->type_id, 4);
    file->Read(&this->field_4c, 4);
    file->Read(&this->field_50, 4);
    file->Read(&this->field_54, 4);
    file->Read(&this->field_58, 4);
    file->Read(&this->field_5c, 4);
    file->Read(&this->field_60, 4);
    file->Read(&this->field_64, 4);
    file->Read(&this->server_id, 4);
    ReadLengthPrefixedString(file, this->str_6c);
    ReadLengthPrefixedString(file, this->str_70);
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
    file->Read(&this->field_08, 4);
    file->Read(&this->field_0c, 4);
    file->Read(&this->field_10, 4);
    file->Read(&this->field_14, 4);
    file->Read(&this->field_18, 4);
    file->Read(&this->field_1c, 4);
    file->Read(&this->field_20, 4);
    file->Read(&this->field_24, 4);
    file->Read(&this->field_28, 4);
    file->Read(&this->field_2c, 4);
    file->Read(&this->vision, 4);
    file->Read(&this->field_34, 4);
    file->Read(&this->field_38, 4);
    ReadLengthPrefixedString(file, this->str_3c);
    file->Read(&this->field_40, 4);
    file->Read(&this->field_44, 4);
    file->Read(&this->field_48, 4);
    file->Read(&this->field_4c, 4);
    file->Read(&this->field_50, 4);
    file->Read(&this->field_54, 4);
    file->Read(&this->field_58, 4);
    file->Read(&this->field_5c, 4);
    file->Read(&this->field_60, 4);
    file->Read(&this->field_64, 4);
    file->Read(&this->field_68, 4);
    file->Read(&this->field_6c, 4);
    file->Read(&this->field_70, 4);
    file->Read(&this->field_74, 4);
    file->Read(&this->field_78, 4);
    file->Read(&this->type_id, 4);
    file->Read(&this->face, 4);
    file->Read(&this->field_84, 4);
    file->Read(&this->field_88, 4);
    file->Read(&this->field_8c, 4);
    file->Read(&this->field_90, 4);
    file->Read(&this->field_94, 4);
    file->Read(&this->field_98, 4);
    file->Read(&this->field_9c, 4);
    file->Read(&this->field_a0, 4);
    file->Read(&this->field_a4, 4);
    file->Read(&this->field_a8, 4);
    file->Read(&this->field_ac, 4);
    file->Read(&this->field_b0, 4);
    file->Read(&this->field_b4, 4);
    file->Read(&this->field_b8, 4);
    file->Read(&this->field_bc, 4);
    file->Read(&this->field_c0, 4);
    file->Read(&this->field_c4, 4);
    ReadLengthPrefixedString(file, this->str_c8);
    file->Read(&this->field_cc, 4);
    ReadLengthPrefixedString(file, this->str_d0);
    file->Read(&this->field_d4, 4);
    ReadLengthPrefixedString(file, this->str_d8);
    file->Read(&this->field_dc, 4);
    file->Read(&this->field_e0, 4);
    file->Read(&this->server_id, 4);
    ReadLengthPrefixedString(file, this->str_e8);
    file->Read(&this->field_ec, 4);
    file->Read(&this->field_f0, 4);
    file->Read(&this->field_f4, 4);
    file->Read(&this->field_f8, 4);
    file->Read(&this->field_fc, 4);
    ReadLengthPrefixedString(file, this->str_100);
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
