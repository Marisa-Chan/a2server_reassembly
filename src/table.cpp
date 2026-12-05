#include "table.h"
#ifdef A2TANGAR_HAT
#include "patch/config_new.h"
#include "patch/flags.h"
#endif

#include <cctype>
#include <cstdlib>
#include <cstring>

#include "core/text_file.h"
#include "game_app.h"
#include "file.h"
#include "item.h"
#include "resource.h"
#include "spell.h"
#include "unit.h"

std::vector<std::string> g_SpellDisplayNames;
std::vector<std::string> g_ArmorDisplayNames;
std::vector<std::string> g_MaterialDisplayNames;
std::vector<std::string> g_ShapeDisplayNames;
std::vector<std::string> g_MagicDisplayNames;
std::vector<std::string> g_WeaponDisplayNames;
std::vector<std::string> g_ShieldDisplayNames;
std::vector<std::string> g_MagicItemDisplayNames;


IMPLEMENT_SERIALIZABLE(TableLine, Serializable, 1); // 6362b0

// 512b33 (client: 50642b)
TableLine::TableLine() {
}

// 513a4f (client: 506f55)
void TableLine::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->name;
    } else {
        ar >> this->name;
    }
    SerializePodVector(ar, this->values);
}

// 512c4d (client: 5064df)
void TableLine::ParseValues(std::string line, int32_t values_count, double* out_values) {
    std::string sanitized;
    sanitized.clear();

    for (int32_t i = 0; i < static_cast<int32_t>(line.size()); i++) {
        const char ch = line[i];
        if (ch != '"') {
            sanitized += ch;
        }
    }

    line = sanitized;
    line += '\t';

    this->values.resize(values_count);

    int32_t value_index = 0;
    int32_t tab_index = StrFind(line, '\t');
    while (tab_index >= 0) {
        if (value_index == 0) {
            this->name = StrLeft(line, tab_index);
        } else if (out_values != nullptr) {
            std::string token = StrLeft(line, tab_index);
            this->ParseValue(token, value_index, nullptr, &out_values[value_index - 1]);
        } else if (tab_index > 0) {
            std::string token = StrLeft(line, tab_index);
            int32_t* dst = &this->values[value_index - 1];
            this->ParseValue(token, value_index, dst, nullptr);
        } else {
            this->values[value_index - 1] = -1;
        }

        line = StrMid(line, tab_index + 1);
        tab_index = StrFind(line, '\t');
        value_index++;
        if (value_index > values_count) {
            break;
        }
    }
}

// 5131c1 (client: 506744)
void TableLine::ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (type_id == 0) {
        this->name = str;
        return;
    }

    if (out_double != nullptr) {
        *out_double = atof(str.c_str());
        return;
    }

    if (out_value == nullptr) {
        return;
    }

    if (static_cast<int32_t>(str.size()) > 0) {
        *out_value = atoi(str.c_str());
    } else {
        *out_value = -1;
    }
}

// inlined in 510502 (client: 501c9e)
uint32_t AlphaMask(std::string str) {
    StrTrimLeft(str);
    StrTrimRight(str);
    std::string compact;
    for (int32_t i = 0; i < static_cast<int32_t>(str.size()); i++) {
        if (str[i] != ' ') {
            compact += str[i];
        }
    }
    str = compact;

    uint32_t mask = 0;
    int32_t length = static_cast<int32_t>(str.size());
    if (length > 31) {
        length = 31;
    }

    for (int32_t i = 1; i <= length; i++) {
        if (std::isalpha(str[i - 1])) {
            mask |= (1u << (i & 31));
        }
    }

    return mask;
}

// 571e50 (client: 5431e0)
WorldEquip::WorldEquip() {
    for (int32_t i = 0; i < 7; i++) {
        this->shape_material_matrix[i] = 0;
    }
}

// 5724b0 (client: 5433c0)
WorldEquip::~WorldEquip() {
}

// 513aa3 (client: 506fa3)
void WorldEquip::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        ar.Write(this->shape_material_matrix.data(), this->shape_material_matrix.size() * sizeof(uint16_t));
    } else {
        ar.Read(this->shape_material_matrix.data(), this->shape_material_matrix.size() * sizeof(uint16_t));
    }

    SerializeStringVector(ar, this->string_array);
}

// 513268 (client: 5067f2)
void WorldEquip::ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (type_id == 1) {
        *out_value = 0;
    } else if (type_id == 2) {
        *out_value = 0;
    } else if (type_id == 6) {
        if (str == "blade") {
            *out_value = weapon_attack::blade;
        } else if (str == "axe") {
            *out_value = weapon_attack::axe;
        } else if (str == "crush") {
            *out_value = weapon_attack::bludgeon;
        } else if (str == "pike") {
            *out_value = weapon_attack::pike;
        } else if (str == "shoot") {
            *out_value = weapon_attack::shooting;
        } else if (str == "fire") {
            *out_value = weapon_attack::staff_fire;
        } else if (str == "water") {
            *out_value = weapon_attack::staff_water;
        } else if (str == "air") {
            *out_value = weapon_attack::staff_air;
        } else if (str == "earth") {
            *out_value = weapon_attack::staff_earth;
        } else if (str == "astral") {
            *out_value = weapon_attack::staff_astral;
        } else {
            *out_value = weapon_attack::unarmed;
        }
    } else {
        TableLine::ParseValue(str, type_id, out_value, out_double);
    }
}

// 578040 (client: 548240)
void WorldEquip::ParseLine(std::string line) {
    this->ParseValues(line, 0x11, nullptr);
}

// 513b68 (client: 50705c)
void MagicItem::ParseLine(std::string line) {
    this->ParseValues(line, 2, nullptr);
    int32_t tabIndex = StrReverseFind(line, '\t');
    this->effect = StrMid(line, tabIndex + 1);
}

// 572740 (client: 5435c0)
MagicItem::MagicItem() {
}

// 5728f0 (client: 5436c0)
MagicItem::~MagicItem() {
}

// 513c13 (client: 507107)
void MagicItem::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        ar.Write(this->shape_material_matrix.data(), 1); // WAT: writing only the first byte? Looks like a typo, but ok.
        ar << this->effect;
    } else {
        ar.Read(this->shape_material_matrix.data(), 1);
        ar >> this->effect;
    }
}

// 572850 (client: 543620)
void MagicItem::ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) {
    TableLine::ParseValue(str, type_id, out_value, out_double);
}

// 572590 (client: 543550)
MatShape::MatShape() {
}

// 572670 (client: 5435a0)
MatShape::~MatShape() {
}

// 5780b0 (client: 5482e0)
void MatShape::ParseLine(std::string line) {
    this->ParseValues(line, 9, (double*)&this->data);
}

// 513b05 (client: 506fff)
void MatShape::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->name;
        ar.Write(&this->data, sizeof(this->data));
    } else {
        ar >> this->name;
        ar.Read(&this->data, sizeof(this->data));
    }
}

// 578120 (client: 5483b0)
void MagicInfo::ParseLine(std::string line) {
    this->ParseValues(line, 0x1c, nullptr);
}

// 5729e0 (client: 543710)
MagicInfo::MagicInfo() {
}

// 572ac0 (client: 543760)
MagicInfo::~MagicInfo() {
}

// 514085 (client: 507515)
void __stdcall SplitCsvLine(std::string line, int count, std::vector<std::string>* items) {
    static char quote_buf[0xA00];

    for (int32_t i = 0; i < count; i++) {
        (*items)[i].clear();
    }

    int32_t tab = StrReverseFind(line, '\t');
    line = StrMid(line, tab + 1) + ',';
    StrTrimLeft(line);
    StrTrimRight(line);

    int32_t len = 0;
    for (int32_t i = 0; line[i] != '\0'; i++) {
        if (line[i] != '"') {
            quote_buf[len] = line[i];
            len = len + 1;
        }
    }
    quote_buf[len] = '\0';
    line = quote_buf;

    int32_t pos = 0;
    int32_t brace = StrFind(line, '{');
    int32_t comma = StrFind(line, ',');
    while ((brace != -1 || comma != -1) && pos < count) {
        if (comma < brace || brace == -1) {
            (*items)[pos] = StrLeft(line, comma);
            pos = pos + 1;
            line = StrRight(line, static_cast<int32_t>(line.size()) - comma - 1);
        } else {
            brace = StrFind(line, '}');
            (*items)[pos] = StrLeft(line, brace + 1);
            pos = pos + 1;
            line = StrRight(line, static_cast<int32_t>(line.size()) - brace - 2);
        }
        StrTrimLeft(line);
        brace = StrFind(line, '{');
        comma = StrFind(line, ',');
    }
}

// 578190 (client: 548450)
void MonsterInfo::ParseLine(std::string line) {
    this->ParseValues(line, 0x3e, nullptr);
    SplitCsvLine(line, 2, &this->equipped_items);
}

// 572b90 (client: 543780)
MonsterInfo::MonsterInfo() {
    this->equipped_items.resize(2);
}

// 572ca0 (client: 543820)
MonsterInfo::~MonsterInfo() {
}

// 513c82 (client: 507170)
void MonsterInfo::ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (out_value == nullptr) {
        TableLine::ParseValue(str, type_id, out_value, out_double);
        return;
    }

    switch (type_id) {
    case 0xe:
        if (str.empty()) {
            *out_value = 0;
        } else if (str == "Poison") {
            *out_value = 1;
        } else if (str == "Cold") {
            *out_value = 2;
        } else if (str == "AP") {
            *out_value = 3;
        }
        break;
    case 0x31:
    case 0x33:
    case 0x35: {
        *out_value = 0;
        if (!str.empty()) {
            for (int32_t i = static_cast<int32_t>(g_GameDataRes.spells.size()) - 1; i >= 1; i--) {
                if (g_GameDataRes.spells[i].name == str) {
                    *out_value = i;
                    break;
                }
            }
        }
        break;
    }
    case 0x39:
        *out_value = 0;
        if (static_cast<int32_t>(str.size()) > 19) {
            *out_value = AlphaMask(str);
        }
        break;
    default:
        TableLine::ParseValue(str, type_id, out_value, out_double);
        break;
    }
}

// 513ff6 (client: 507486)
void MonsterInfo::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        for (int32_t i = 0; i < 2; i++) {
            ar << this->equipped_items[i];
        }
    } else {
        for (int32_t i = 0; i < 2; i++) {
            ar >> this->equipped_items[i];
        }
    }
}

// 578220 (client: 548510)
void HumanInfo::ParseLine(std::string line) {
    this->ParseValues(line, 0x1a, nullptr);
    SplitCsvLine(line, 10, &this->equipped_items);
}

// 572d80 (client: 543870)
HumanInfo::HumanInfo() {
    this->equipped_items.resize(10);
}

// 572e90 (client: 543910)
HumanInfo::~HumanInfo() {
}

// 5143a6 (client: 50781d)
void HumanInfo::ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (type_id == 0x1A) {
        *out_value = 0;
        if (static_cast<int32_t>(str.size()) > 19) {
            *out_value = AlphaMask(str);
        }
        return;
    }

    TableLine::ParseValue(str, type_id, out_value, out_double);
}

// 514a3a (client: 507d03)
void HumanInfo::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        for (int32_t i = 0; i < 10; i++) {
            ar << this->equipped_items[i];
        }
    } else {
        for (int32_t i = 0; i < 10; i++) {
            ar >> this->equipped_items[i];
        }
    }
}

// 5782b0 (client: 5485d0)
void BuildingInfo::ParseLine(std::string line) {
    this->ParseValues(line, 6, nullptr);
}

// 572f70 (client: 543960)
BuildingInfo::BuildingInfo() {
}

// 573050 (client: 5439b0)
BuildingInfo::~BuildingInfo() {
}

// 514ac9 (client: 507d92)
void BuildingInfo::ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (5 <= type_id && type_id <= 6) {
        uint32_t mask = 0;
        int32_t length = static_cast<int32_t>(str.size());
        if (length > 32) {
            length = 32;
        }

        for (int32_t i = 0; i < length; i++) {
            if (str[i] == '1') {
                mask |= (1u << (i & 31));
            }
        }

        *out_value = mask;
        return;
    }

    TableLine::ParseValue(str, type_id, out_value, out_double);
}

// 514bce (client: 507e8e)
void BuildingInfo::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);
}

// 578320 (client: 548670)
void SpellInfo::ParseLine(std::string line) {
    this->ParseValues(line, 0x16, nullptr);
    int32_t tabIndex = StrReverseFind(line, '\t');
    this->effect = StrMid(line, tabIndex + 1);
}

// 573120 (client: 5439d0)
SpellInfo::SpellInfo() {
}

// 573210 (client: 543a60)
SpellInfo::~SpellInfo() {
}

// 514f41 (client: 507fe7)
void SpellInfo::ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) {
    switch (type_id) {
    case 0:
        this->name = str;
        return;
    case 3:
        if (str.empty()) {
            *out_value = magic_sphere::none;
        } else {
            switch (str[0]) {
            case 'A':
                *out_value = magic_sphere::air;
                break;
            case 'F':
                *out_value = magic_sphere::fire;
                break;
            case 'G':
                *out_value = magic_sphere::earth;
                break;
            case 'I':
                *out_value = magic_sphere::astral;
                break;
            case 'W':
                *out_value = magic_sphere::water;
                break;
            default:
                *out_value = magic_sphere::none;
                break;
            }
        }
        break;
    case 5:
        *out_value = (_stricmp(str.c_str(), "Unit") == 0) ? Spell::TARGET_UNIT : Spell::TARGET_AREA;
        break;
    case 6:
        *out_value = (_stricmp(str.c_str(), "Spell Effect") == 0) ? Spell::DELIVERY_PROJECTILE : Spell::DELIVERY_INSTANT;
        break;
    case 9:
        if (str == "Point") {
            *out_value = Spell::DIST_POINT;
        } else if (StrFind(str, "Round") > 0) {
            *out_value = Spell::DIST_ROUND;
        } else if (StrFind(str, "Long") > 0) {
            *out_value = Spell::DIST_LONG_WALL;
        } else if (StrFind(str, "Phase") > 0) {
            *out_value = Spell::DIST_PHASED_WAVE;
        } else {
            *out_value = Spell::DIST_DEFAULT_AREA;
        }
        break;
    case 0x0E:
        *out_value = (_stricmp(str.c_str(), "Hang On Unit") == 0) ? Spell::APPLY_HANG_ON_UNIT : Spell::APPLY_INSTANT;
        break;          
    default:
        if (out_double == nullptr) {
            if (str.empty()) {
                *out_value = -1;
            } else {
                *out_value = atoi(str.c_str());
            }
        } else {
            *out_double = atof(str.c_str());
        }
        break;
    }
}

// 51520f (client: 508293)
void SpellInfo::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        ar << this->effect;
    } else {
        ar >> this->effect;
    }
}

// 509e1a (client: 5019b3)
GameDataRes::GameDataRes() {
    this->loaded = 0;
}

// 56f280 (client: 540f70)
GameDataRes::~GameDataRes() = default;

// 50e0f0 (client: 503833)
void GameDataRes::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        SerializeStringVector(ar, g_MaterialDisplayNames);
        ar << static_cast<int32_t>(this->shapes.size());
        for (int32_t i = 0; i < static_cast<int32_t>(this->shapes.size()); i++) {
            this->shapes[i].Serialize(ar);
        }
        ar << static_cast<int32_t>(this->materials.size());
        for (int32_t i = 0; i < static_cast<int32_t>(this->materials.size()); i++) {
            this->materials[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_ShapeDisplayNames);
        ar << static_cast<int32_t>(this->magics.size());
        for (int32_t i = 0; i < static_cast<int32_t>(this->magics.size()); i++) {
            this->magics[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_ArmorDisplayNames);
        ar << static_cast<int32_t>(this->armors.size());
        for (int32_t i = 1; i < static_cast<int32_t>(this->armors.size()); i++) {
            this->armors[i].Serialize(ar);
        }
        ar << static_cast<int32_t>(this->shields.size());
        for (int32_t i = 1; i < static_cast<int32_t>(this->shields.size()); i++) {
            this->shields[i].Serialize(ar);
        }
        ar << static_cast<int32_t>(this->weapons.size());
        for (int32_t i = 1; i < static_cast<int32_t>(this->weapons.size()); i++) {
            this->weapons[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_MagicDisplayNames);
        ar << static_cast<int32_t>(this->magic_items.size());
        for (int32_t i = 1; i < static_cast<int32_t>(this->magic_items.size()); i++) {
            this->magic_items[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_WeaponDisplayNames);
        ar << static_cast<int32_t>(this->monsters.size());
        for (int32_t i = 1; i < static_cast<int32_t>(this->monsters.size()); i++) {
            this->monsters[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_ShieldDisplayNames);
        ar << static_cast<int32_t>(this->humans.size());
        for (int32_t i = 1; i < static_cast<int32_t>(this->humans.size()); i++) {
            this->humans[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_MagicItemDisplayNames);
        ar << static_cast<int32_t>(this->buildings.size());
        for (int32_t i = 1; i < static_cast<int32_t>(this->buildings.size()); i++) {
            this->buildings[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_SpellDisplayNames);
        ar << static_cast<int32_t>(this->spells.size());
        for (int32_t i = 1; i < static_cast<int32_t>(this->spells.size()); i++) {
            this->spells[i].Serialize(ar);
        }
    } else {
        SerializeStringVector(ar, g_MaterialDisplayNames);
        int32_t count = 0;
        ar >> count;
        this->shapes.resize(count);
        for (int32_t i = 0; i < static_cast<int32_t>(this->shapes.size()); i++) {
            this->shapes[i].Serialize(ar);
        }
        ar >> count;
        this->materials.resize(count);
        for (int32_t i = 0; i < static_cast<int32_t>(this->materials.size()); i++) {
            this->materials[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_ShapeDisplayNames);
        ar >> count;
        this->magics.resize(count);
        for (int32_t i = 0; i < static_cast<int32_t>(this->magics.size()); i++) {
            this->magics[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_ArmorDisplayNames);
        ar >> count;
        this->armors.resize(count);
        for (int32_t i = 1; i < static_cast<int32_t>(this->armors.size()); i++) {
            this->armors[i].Serialize(ar);
        }
        ar >> count;
        this->shields.resize(count);
        for (int32_t i = 1; i < static_cast<int32_t>(this->shields.size()); i++) {
            this->shields[i].Serialize(ar);
        }
        ar >> count;
        this->weapons.resize(count);
        for (int32_t i = 1; i < static_cast<int32_t>(this->weapons.size()); i++) {
            this->weapons[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_MagicDisplayNames);
        ar >> count;
        this->magic_items.resize(count);
        for (int32_t i = 1; i < static_cast<int32_t>(this->magic_items.size()); i++) {
            this->magic_items[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_WeaponDisplayNames);
        ar >> count;
        this->monsters.resize(count);
        for (int32_t i = 1; i < static_cast<int32_t>(this->monsters.size()); i++) {
            this->monsters[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_ShieldDisplayNames);
        ar >> count;
        this->humans.resize(count);
        for (int32_t i = 1; i < static_cast<int32_t>(this->humans.size()); i++) {
            this->humans[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_MagicItemDisplayNames);
        ar >> count;
        this->buildings.resize(count);
        for (int32_t i = 1; i < static_cast<int32_t>(this->buildings.size()); i++) {
            this->buildings[i].Serialize(ar);
        }

        SerializeStringVector(ar, g_SpellDisplayNames);
        ar >> count;
        this->spells.resize(count);
        for (int32_t i = 1; i < static_cast<int32_t>(this->spells.size()); i++) {
            this->spells[i].Serialize(ar);
        }
    }
}

// 50d8ba (client: 502fe1) - Find shape index by item name string
uint8_t GameDataRes::FindShapeIndex(std::string* name, std::string* out) {
    for (int32_t i = static_cast<int32_t>(this->shapes.size()) - 1; i >= 0; i--) {
        int32_t pos = StrFind(*name, this->shapes[i].name);
        if (pos != -1) {
            if (out != nullptr) {
                *out = StrLeft(*name, pos) + StrMid(*name, static_cast<int32_t>(this->shapes[i].name.size()) + 1);
            }
            return static_cast<uint8_t>(i);
        }
    }

    if (out != nullptr) {
        *out = *name;
    }
    return item_shape::common;
}

// 50da04 (client: 50312d) - Find material index by item name string
uint8_t GameDataRes::FindMaterialIndex(std::string* name, std::string* out) {
    for (int32_t i = static_cast<int32_t>(this->materials.size()) - 1; i >= 0; i--) {
        int32_t pos = StrFind(*name, this->materials[i].name);
        if (pos != -1) {
            if (out != nullptr) {
                *out = StrLeft(*name, pos) + StrMid(*name, static_cast<int32_t>(this->materials[i].name.size()) + 1);
            }
            return static_cast<uint8_t>(i);
        }
    }

    if (out != nullptr) {
        *out = *name;
    }
    return material::none;
}

// 50db4e (client: 503270) - Extract base name and braced property from item name
std::string* GameDataRes::SplitItemName(std::string* out1, const std::string* in_name, std::string* base_name_out) {
    int32_t brace_open = StrFind(*in_name, '{');
    if (brace_open == -1) {
        *base_name_out = *in_name;
        *out1 = "";
        return out1;
    }

    *base_name_out = StrLeft(*in_name, brace_open);
    StrTrimRight(*base_name_out);

    int32_t brace_close = StrFind(*in_name, '}');
    if (brace_close == -1) {
        brace_close = static_cast<int32_t>(in_name->size());
    }

    std::string temp = StrLeft(*in_name, brace_close);
    *out1 = StrMid(temp, brace_open + 1);
    return out1;
}

// 510502 (client: 504609) - Look up an item template by name
Item* GameDataRes::FindItemTemplate(std::string* name) {
    std::string base_name;
    std::string extra;
    this->SplitItemName(&extra, name, &base_name);

    uint8_t shape_id = this->FindShapeIndex(&base_name, &base_name);
    uint8_t material_id = this->FindMaterialIndex(&base_name, &base_name);

    std::string stripped_name = base_name;
    this->StripMaterialPrefix(material_id, &stripped_name);

    for (int32_t i = static_cast<int32_t>(this->armors.size()) - 1; i >= 1; i--) {
        if (stripped_name == this->armors[i].name) {
            Item* item = new Armor(shape_id, material_id, (uint8_t)i);
            if (static_cast<int32_t>(extra.size()) > 0) {
                item->ApplyPropertyString(extra);
            }
            return item;
        }
    }

    for (int32_t i = static_cast<int32_t>(this->weapons.size()) - 1; i >= 1; i--) {
        if (base_name == this->weapons[i].name) {
            Item* item = new Weapon(shape_id, material_id, (uint8_t)i);
            if (static_cast<int32_t>(extra.size()) > 0) {
                item->ApplyPropertyString(extra);
            }
            return item;
        }
    }

    int32_t shield_pos = StrFind(base_name, " Shield");
    if (shield_pos > 0) {
        stripped_name = StrLeft(base_name, shield_pos);
    } else {
        stripped_name = base_name;
    }
    this->StripMaterialPrefix(material_id, &stripped_name);

    for (int32_t i = static_cast<int32_t>(this->shields.size()) - 1; i >= 1; i--) {
        if (stripped_name == this->shields[i].name) {
            Item* item = new Shield(shape_id, material_id, (uint8_t)i);
            if (static_cast<int32_t>(extra.size()) > 0) {
                item->ApplyPropertyString(extra);
            }
            return item;
        }
    }

    for (int32_t i = static_cast<int32_t>(this->magic_items.size()) - 1; i >= 1; i--) {
        if (base_name == this->magic_items[i].name) {
            Item* item = new Item(item_slot::magic_item, (uint8_t)i);
            if (static_cast<int32_t>(extra.size()) > 0) {
                item->_effects.clear();
                item->ApplyPropertyString(extra);
            }
            return item;
        }
    }

    LogMessage("Invalid item " + *name);
    return nullptr;
}

// 510f88 (client: 504b43) - Create an item.
Item* GameDataRes::CreateItem(uint8_t slot, uint8_t shape_id, uint8_t material_id, uint8_t item_data_id) {
    if (slot == item_slot::weapon) {
        return new Weapon(shape_id, material_id, item_data_id);
    }
    if (slot == item_slot::shield) {
        return new Shield(shape_id, material_id, item_data_id);
    }
    if (slot >= item_slot::unused_3 && slot <= item_slot::extra_13) {
        return new Armor(shape_id, material_id, item_data_id);
    }
    if (slot == item_slot::magic_item) {
        return new Item(item_slot::magic_item, item_data_id);
    }
    return nullptr;
}

// 510ee6 (client: 504aab) - Create a new item instance by item data ID
Item* GameDataRes::CreateItemById(uint16_t raw_item_id) {
    ItemId item_id = raw_item_id;

    if (item_id.slot == item_slot::magic_item) {
        return this->CreateItem(item_id.slot, 0, 0, item_id.magic_item_id);
    }

    return this->CreateItem(item_id.slot, item_id.shape_id, item_id.material_id, item_id.equip_id);
}

// 50dc69 (client: 50338b) - Strip material-specific prefix from item name
void GameDataRes::StripMaterialPrefix(int material_id, std::string* name) {
    if (StrFind(this->materials[material_id].name, "Leather") != -1) {
        StrTrimLeft(*name);
        *name = "Soft " + *name;
    } else if (StrFind(this->materials[material_id].name, "Wood") != -1) {
        StrTrimLeft(*name);
        *name = "Wooden " + *name;
    }
}

// 50ddae (client: 5034d2) - Get monster data index from encoded item type/face
int GameDataRes::GetMonsterDataIndex(uint8_t type_id, uint8_t face) {
    if (type_id < unit_type::monster_first && type_id != unit_type::boss_a && type_id != unit_type::boss_b) {
        for (int32_t i = 1; i < static_cast<int32_t>(this->humans.size()); i++) {
            if (static_cast<int32_t>(this->humans[i].name.size()) != 0 && this->humans[i].Values()[0].type_id == type_id) {
                return i;
            }
        }
    } else {
        for (int32_t i = 1; i < static_cast<int32_t>(this->monsters.size()); i++) {
            if (static_cast<int32_t>(this->monsters[i].name.size()) != 0 && this->monsters[i].Values()[0].type_id == type_id && this->monsters[i].Values()[0].face == face) {
                return i;
            }
        }
    }

    return 0;
}

// 50df19 (client: 503646) - Get random recruitable monster index for inn reward
int GameDataRes::GetRandomRecruitIndex(int experience) {
    int result = 0;
    int best_exp = 1;

    for (int i = 1; i < static_cast<int32_t>(this->monsters.size()); i++) {
        MonsterInfo& monster = this->monsters[i];

        // Skip fake entries?
        if (static_cast<int32_t>(monster.name.size()) == 0) {
            continue;
        }

        MonsterInfoData* data = monster.Values().data();

#ifdef A2TANGAR_HAT
        // change_inn_reward_mob hook (50DF19): wider type range with a
        // longer exclusion list (ghosts, flyers, casters, campaign mercs);
        // on quest maps only turtles (type 76) are allowed
        static const int excluded_type_ids[] = {
            unit_type::ghost,
            unit_type::bat,
            unit_type::dragon,
            unit_type::urd,
            unit_type::bee,
            unit_type::orc_shaman,
            unit_type::zombie,
            unit_type::skeleton,
            unit_type::skeleton_mage_a,
            unit_type::skeleton_mage_b,
            unit_type::necromancer,
            unit_type::druid,
            unit_type::catapult,
            unit_type::merc_troll,
            unit_type::spider,
            unit_type::succubus,
        };
        if (Config::ServerID >= QUEST_T1) {
            if (data->type_id != unit_type::summon_turtle) {
                continue;
            }
        } else {
            if (data->type_id <= unit_type::humanoid_last || data->type_id > unit_type::monster_last) {
                continue;
            }
            bool excluded = false;
            for (int ex : excluded_type_ids) {
                if (data->type_id == ex) {
                    excluded = true;
                    break;
                }
            }
            if (excluded) {
                continue;
            }
        }
#else
        // type_id must be in range [0x40, 0x62]
        if (data->type_id < unit_type::monster_first || data->type_id > unit_type::skeleton_mage_b) {
            continue;
        }

        // Skip type_id 0x45 with face == 1 (Ghost.1)
        if (data->type_id == unit_type::ghost && data->face == 1) {
            continue;
        }

        // Skip type_id 0x52 and 0x59 (F_Zombie.1 and F_Skeleton.1)
        if (data->type_id == unit_type::zombie || data->type_id == unit_type::skeleton) {
            continue;
        }
#endif

        // Skip level 5 mobs
        if (StrFind(monster.name, ".5") != -1) {
            continue;
        }

        // Find monster with highest experience that's <= input experience
        if (data->experience <= experience && data->experience > best_exp) {
            result = i;
            best_exp = data->experience;
        }
    }

    return result;
}

// 5126a2 (client: 50625b) - Get monster table index by type and face
int GameDataRes::GetMonsterTableIndex(uint8_t type, uint8_t face) {
    for (int32_t i = static_cast<int32_t>(this->monsters.size()) - 1; i > 0; i--) {
        if (static_cast<int32_t>(this->monsters[i].values.size()) == 0) {
            continue;
        }

        MonsterInfoData* data = this->monsters[i].Values().data();
        if (data->type_id == type && data->face == face) {
            return i;
        }
    }

    return 0;
}

// 5125a8 (client: 506157)
int32_t GameDataRes::FindHumanByServerId(int32_t id) {
    for (int i = static_cast<int32_t>(this->humans.size()) - 1; i > 0; i--) {
        if (static_cast<int32_t>(this->humans[i].values.size()) && this->humans[i].Values()[0].server_id == id) {
            return i;
        }
    }
    return 0;
}

// 512625 (client: 5061d9)
int32_t GameDataRes::FindMonsterByServerId(int32_t id) {
    for (int i = static_cast<int32_t>(this->monsters.size()) - 1; i > 0; i--) {
        if (static_cast<int32_t>(this->monsters[i].values.size()) && this->monsters[i].Values()[0].server_id == id) {
            return i;
        }
    }
    return 0;
}

// 514be7 (client: 507ea7) - post-process magic data after parsing Magic.txt
void GameDataRes::PostProcessMagicData() {
    std::vector<int32_t>& base_values = this->magics[0].values;
    base_values.resize(28);

    for (int32_t i = 4; i < 28; i++) {
        base_values[i] = 0;
    }

    int32_t magic_count = static_cast<int32_t>(this->magics.size());
    for (int32_t col = 4; col < 28; col++) {
        for (int32_t row = 1; row < magic_count; row++) {
            int32_t& value = this->magics[row].values[col];
            if (value < 0) {
                value = 0;
            }
            value += this->magics[row - 1].values[col];
        }
    }
}

// The original returns an inverted convention (0 = ok, 1 = "not found"); the
// migrated callers check !OpenText instead. It also consumes the first (header)
// line via ReadString into a write-only global (006cf388 family), now a local.
// 50a26b (client: 501bbf)
int OpenText(const std::string& path, TextFile& file) {
    bool success = file.Open(path.c_str(), TextFile::kRead);
    if (!success) {
        LogMessage("Error - file " + path + " not found");
        return 0;
    }

    std::string header_line;
    file.ReadString(header_line);
    return 1;
}

// 50a345 (client: 501c9e)
int GameDataRes::ParseTxtFiles(const std::string& path) {
    std::string line;
    TextFile file;

    if (!OpenText(path + "Spells.txt", file)) {
        return 1;
    }
    this->spells.resize(35);

    // Vanilla code populates these from global strings via `5138ED`, and strings aren't written to, so it seems they're empty.
    g_SpellDisplayNames.resize(0);
    VecSetAtGrow(g_SpellDisplayNames, 0, "");

    int32_t index = 1;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (StrFind(line, "rem") == 0) {
            index++;
            continue;
        }
        if (static_cast<int32_t>(this->spells.size()) <= index) {
            this->spells.resize(index + 1);
        }
        this->spells[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Armors.txt", file)) {
        return 1;
    }
    this->armors.resize(15);
    g_ArmorDisplayNames.resize(0);
    VecSetAtGrow(g_ArmorDisplayNames, 0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (static_cast<int32_t>(this->armors.size()) <= index) {
            this->armors.resize(index + 1);
        }
        this->armors[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Materials.txt", file)) {
        return 1;
    }
    this->materials.resize(16);
    g_MaterialDisplayNames.resize(0);
    VecSetAtGrow(g_MaterialDisplayNames, 0, "");
    index = 0;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 12 || line[0] == '\t') {
            continue;
        }
        if (static_cast<int32_t>(this->materials.size()) <= index) {
            this->materials.resize(index + 1);
        }
        this->materials[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Shapes.txt", file)) {
        return 1;
    }
    this->shapes.resize(7);
    g_ShapeDisplayNames.resize(0);
    VecSetAtGrow(g_ShapeDisplayNames, 0, "");
    index = 0;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 12 || line[0] == '\t') {
            continue;
        }
        if (static_cast<int32_t>(this->shapes.size()) <= index) {
            this->shapes.resize(index + 1);
        }
        this->shapes[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Magic.txt", file)) {
        return 1;
    }
    this->magics.resize(24);
    g_MagicDisplayNames.resize(0);
    VecSetAtGrow(g_MagicDisplayNames, 0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (StrFind(line, "rem") == 0) {
            index++;
            continue;
        }
        if (static_cast<int32_t>(this->magics.size()) <= index) {
            this->magics.resize(index + 1);
        }
        this->magics[index].ParseLine(line);
        index++;
    }
    file.Close();
    this->PostProcessMagicData();

    if (!OpenText(path + "Weapons.txt", file)) {
        return 1;
    }
    this->weapons.resize(20);
    g_WeaponDisplayNames.resize(0);
    VecSetAtGrow(g_WeaponDisplayNames, 0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (static_cast<int32_t>(this->weapons.size()) <= index) {
            this->weapons.resize(index + 1);
        }
        this->weapons[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Shields.txt", file)) {
        return 1;
    }
    this->shields.resize(4);
    g_ShieldDisplayNames.resize(0);
    VecSetAtGrow(g_ShieldDisplayNames, 0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (static_cast<int32_t>(this->shields.size()) <= index) {
            this->shields.resize(index + 1);
        }
        this->shields[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Magic Items.txt", file)) {
        return 1;
    }
    this->magic_items.resize(10);
    g_MagicItemDisplayNames.resize(0);
    VecSetAtGrow(g_MagicItemDisplayNames, 0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (static_cast<int32_t>(this->magic_items.size()) <= index) {
            this->magic_items.resize(index + 1);
        }
        this->magic_items[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Units.txt", file)) {
        return 1;
    }
    this->monsters.resize(64);
    index = 64;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (StrFind(line, "rem") == 0) {
            index++;
            continue;
        }
        if (StrFind(line, "goto") == 0) {
            index = 26;
            continue;
        }
        if (static_cast<int32_t>(this->monsters.size()) <= index) {
            this->monsters.resize(index + 1);
        }
        this->monsters[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Humans.txt", file)) {
        return 1;
    }
    this->humans.resize(5);
    index = 1;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (StrFind(line, "rem") == 0) {
            index++;
            continue;
        }
        if (static_cast<int32_t>(this->humans.size()) <= index) {
            this->humans.resize(index + 1);
        }
        this->humans[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Buildings.txt", file)) {
        return 1;
    }
    this->buildings.resize(20);
    index = 1;
    while (file.ReadString(line)) {
        if (static_cast<int32_t>(line.size()) < 2 || line[0] == '\t') {
            continue;
        }
        if (static_cast<int32_t>(this->buildings.size()) <= index) {
            this->buildings.resize(index + 1);
        }
        this->buildings[index].ParseLine(line);
        index++;
    }
    file.Close();

    return 0;
}

// 50d421 (client: 502b5a)
int GameDataRes::ParseDataBin(const std::string& path) {
    DiskFile file;
    std::string filename = path + "Data.bin";

    if (!file.Open(filename.c_str(), BinaryFile::kRead)) {
#ifndef A2CLIENT
        try {
            if (!Resources::TryStaticAddResFile("World_srv.res") && !Resources::TryStaticAddResFile("World.res")) {
                return 1;
            }
        } catch (const FileException&) {
            return 1;
        }
#else
        // Retail: only World.res exists as a fallback (50d545).
        try {
            Resources::StaticAddResFile("World.res");
        } catch (const FileException&) {
            return 1;
        }
#endif

        ResArchiveFile file2;
        if (!file2.Open("World\\Data\\Data.bin", BinaryFile::kRead)) {
            return 1;
        }

        BinaryArchive ar(&file2, BinaryArchive::kLoad);
        try {
            this->Serialize(ar);
        } catch (const ArchiveException&) {
            LogMessage("Invalid or outdated " + filename);
            ar.Close();
            return 2;
        }
        ar.Close();

        return 0;
    }

    BinaryArchive ar(&file, BinaryArchive::kLoad);
    try {
        this->Serialize(ar);
    } catch (const ArchiveException&) {
        LogMessage("Invalid or outdated " + filename);
        ar.Close();
        return 2;
    }
    ar.Close();

    return 0;
}

// 50d7c2 (client: 502eec)
void GameDataRes::WriteDataBin(const std::string& path) {
    DiskFile file;
    std::string filename = path + "Data.bin";

    if (!file.Open(filename.c_str(), BinaryFile::kCreate | BinaryFile::kWrite)) {
        return;
    }

    BinaryArchive ar(&file, BinaryArchive::kStore);
    this->Serialize(ar);
    ar.Close();
    file.Close();
}

// 50a15f (client: 501ab3)
int GameDataRes::ParseWorldIn(const std::string& path) {
    if (this->loaded != 0) {
        return 0;
    }

    int result = this->ParseDataBin(path);
    if (result != 0) {
        if (result != 1) {
            return 2;
        }

        LogMessage("StaticData files not found");
        LogMessage("Parsing .txt files");

        int txt_result = this->ParseTxtFiles(path);
        if (txt_result != 0) {
            LogMessage("Error loading .txt files");
            return 1;
        }

        LogMessage("Writing new .bin file");
        this->WriteDataBin(path);
    }

    this->loaded = 1;
    return 0;
}
